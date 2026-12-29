import CPong3D
import Foundation
import Metal
import simd

// Section 06 — phare : faisceau volumétrique tournant et bloom fort.
// Procédural seulement. Noms préfixés Phare / phare pour éviter les collisions.
// Ne remplace aucun décor existant : s'aligne sur les phares déjà dessinés
// (Nouvelle-Écosse, Nouveau-Brunswick, Terre-Neuve) et en ajoute un, plus loin,
// dans les autres arènes.

// MARK: - Paramètres (réglables, voir README.md)

enum PhareParams {
    /// Vitesse angulaire (rad/s), identique au décor RegionScenery.lighthouse.
    static let vitesse: Float = 1.6
    /// Inclinaison vers le bas (rad) pour balayer le terrain.
    static let pitch: Float = -0.16
    /// Demi-angle du cône (rad) ≈ 10,3°.
    static let demiAngle: Float = 0.180
    /// Longueur du faisceau (unités monde).
    static let longueur: Float = 34
    /// Densité volumétrique (diffusion).
    static let densite: Float = 2.35
    /// Facteur de Henyey-Greenstein (diffusion avant, 0…1).
    static let phaseG: Float = 0.78
    /// Amplitude de la poussière procédurale (0…1).
    static let poussiere: Float = 0.42
    /// Intensité du faisceau (avant le bloom).
    static let intensiteFaisceau: Float = 2.8
    /// Intensité du bloom (beaucoup plus forte que les lueurs actuelles).
    static let intensiteBloom: Float = 5.4
    /// Rayon de base du halo (unités monde, au niveau de la lanterne).
    static let rayonBloom: Float = 2.4
    /// Étirement anamorphique horizontal.
    static let anamorphique: Float = 3.6
    /// Budget d'instances (cubes + sphères de lueur) par image : `GfxProfile.phareBudget` (30 / 50 / 400).
    /// Pas de marche volumétrique (valeur du nuanceur ; remplacée par `GfxProfile.phareSteps` à la compilation).
    static let pasMarche = 22
}

/// Uniformes GPU du phare (alignés sur 16 octets : float4x4 + float4 seulement).
struct PhareGPU {
    var viewProj: float4x4
    var model: float4x4
    var camera: SIMD4<Float>
    var origin: SIMD4<Float>   // xyz lanterne, w demi-angle
    var dirLen: SIMD4<Float>   // xyz direction unitaire, w longueur
    var color: SIMD4<Float>    // rgb, a intensité faisceau
    var params: SIMD4<Float>   // x densité, y phaseG, z temps, w poussière
    var bloom: SIMD4<Float>    // x intensité, y rayon, z anamorphique, w éblouissement
    var screen: SIMD4<Float>   // x largeur, y hauteur, z alpha arène, w pulsation
}

private let phareShaderSrc = """
#include <metal_stdlib>
using namespace metal;

const int PHARE_HARD = 0;

struct PhareGPU {
    float4x4 viewProj;
    float4x4 model;
    float4 camera;
    float4 origin;
    float4 dirLen;
    float4 color;
    float4 params;
    float4 bloom;
    float4 screen;
};

struct PhareVin {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
};
struct PhareVout {
    float4 pos [[position]];
    float3 world;
};

vertex PhareVout phareBeamVS(PhareVin in [[stage_in]],
                             constant PhareGPU &u [[buffer(1)]]) {
    PhareVout o;
    float4 w = u.model * float4(in.pos, 1.0);
    o.world = w.xyz;
    o.pos = u.viewProj * w;
    return o;
}

static float phareHash13(float3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

static float phareDust(float3 p, float t) {
    float n = 0.0;
    n += phareHash13(floor(p * 1.6 + float3(t * 0.13, t * 0.07, -t * 0.05))) * 0.55;
    n += phareHash13(floor(p * 3.7 + float3(-t * 0.09, t * 0.16, t * 0.04))) * 0.30;
    n += phareHash13(floor(p * 8.1 + float3(t * 0.21, -t * 0.11, t * 0.08))) * 0.15;
    return n;
}

static float phareHG(float cosTheta, float g) {
    float g2 = g * g;
    float den = 1.0 + g2 - 2.0 * g * cosTheta;
    den = max(den, 1e-4);
    return (1.0 - g2) / (12.5663706 * den * sqrt(den));
}

/* Intersection d'un rayon avec un cône fini (une nappe) + disque de base.
   Renvoie false s'il n'y a pas d'intervalle visible. */
static bool phareIntersect(float3 ro, float3 rd, float3 A, float3 D,
                           float cosA, float tanA, float L,
                           thread float &tEnter, thread float &tExit) {
    float tmin = 1e9;
    float tmax = -1e9;
    int hits = 0;
    float cos2 = cosA * cosA;
    float3 V = ro - A;
    float dv = dot(rd, D);
    float vv = dot(V, D);
    float a = dv * dv - cos2 * dot(rd, rd);
    float b = 2.0 * (dv * vv - cos2 * dot(rd, V));
    float c = vv * vv - cos2 * dot(V, V);
    float disc = b * b - 4.0 * a * c;
    if (abs(a) > 1e-7 && disc > 0.0) {
        float s = sqrt(disc);
        float2 ts = float2((-b - s) / (2.0 * a), (-b + s) / (2.0 * a));
        for (int i = 0; i < 2; i++) {
            float t = ts[i];
            if (t < 0.0) continue;
            float along = dot(V + rd * t, D);
            if (along >= 0.0 && along <= L) {
                tmin = min(tmin, t);
                tmax = max(tmax, t);
                hits += 1;
            }
        }
    }
    /* Disque de la base (plan A + D * L). */
    if (abs(dv) > 1e-5) {
        float tP = (L - vv) / dv;
        if (tP > 0.0) {
            float3 p = V + rd * tP;
            float3 radial = p - D * L;
            if (dot(radial, radial) <= (L * tanA * 1.03) * (L * tanA * 1.03)) {
                tmin = min(tmin, tP);
                tmax = max(tmax, tP);
                hits += 1;
            }
        }
    }
    /* Caméra à l'intérieur du cône : on part de t = 0. */
    float along0 = vv;
    float3 rad0 = V - D * along0;
    float R0 = along0 * tanA;
    bool inside = (along0 > 0.02 && along0 < L && dot(rad0, rad0) < R0 * R0);
    if (inside) {
        tmin = 0.0;
        hits += 1;
    }
    if (hits < 1 || tmax <= tmin) return false;
    tEnter = max(tmin, 0.0);
    tExit = tmax;
    return tExit > tEnter + 0.01;
}

fragment float4 phareBeamPS(PhareVout in [[stage_in]],
                            constant PhareGPU &u [[buffer(1)]]) {
    float3 A = u.origin.xyz;
    float3 D = normalize(u.dirLen.xyz);
    float L = u.dirLen.w;
    float halfA = u.origin.w;
    float cosA = cos(halfA);
    float tanA = tan(halfA);
    float3 ro = u.camera.xyz;
    float3 rd = normalize(in.world - ro);
    /* On rasterise les faces arrière : le fragment est sur la sortie du volume. */
    float tEnd = length(in.world - ro);
    float t0, t1;
    if (!phareIntersect(ro, rd, A, D, cosA, tanA, L, t0, t1)) {
        return float4(0.0);
    }
    t0 = max(t0, 0.02);
    t1 = min(t1, tEnd + 0.15);
    if (t1 <= t0) return float4(0.0);

    const int STEPS = 22;
    float density = u.params.x;
    float g = u.params.y;
    float tTime = u.params.z;
    float dustAmt = u.params.w;
    float intensity = u.color.a;
    float3 beamCol = u.color.rgb;
    /* Palette du faisceau : affichage. Hard as Fuck linéarise une fois
       avant l'écriture dans rgba16Float. Léger et Moyen gardent le sRGB. */
    if (PHARE_HARD > 0) {
        beamCol = pow(max(beamCol, float3(0.0)), float3(2.2));
    }
    float alphaArena = u.screen.z;
    float beat = u.screen.w;

    float3 acc = float3(0.0);
    float transm = 1.0;
    float span = t1 - t0;
    float dt = span / float(STEPS);
    for (int i = 0; i < STEPS; i++) {
        float t = t0 + (float(i) + 0.5) * dt;
        float3 p = ro + rd * t;
        float along = dot(p - A, D);
        if (along < 0.0 || along > L) continue;
        float3 radial = (p - A) - D * along;
        float radius = along * tanA + 1e-3;
        float nAxis = length(radial) / radius;
        if (nAxis > 1.0) continue;
        /* Cœur chaud + halo plus doux sur les bords du cône. */
        float core = pow(saturate(1.0 - nAxis), 4.0);
        float soft = pow(saturate(1.0 - nAxis), 1.15);
        float profile = soft * (0.32 + 0.68 * core);
        float att = 1.0 / (1.0 + 0.0075 * along * along);
        float endFade = 1.0 - smoothstep(L * 0.72, L, along);
        float dust = mix(1.0, 0.55 + 0.75 * phareDust(p, tTime), dustAmt);
        float dens = density * profile * att * endFade * dust;
        dens *= (0.88 + 0.20 * beat);
        float3 toLamp = normalize(A - p);
        float phase = phareHG(saturate(dot(-rd, toLamp)), g);
        float3 scatter = beamCol * dens * (0.28 + 1.65 * phase) * dt * intensity;
        acc += transm * scatter;
        transm *= exp(-dens * dt * 1.15);
        if (transm < 0.02) break;
    }
    acc *= alphaArena;
    /* Aucune opacité propre : mélange additif comme glowPS. */
    return float4(acc, 0.0);
}

struct PhareBloomOut {
    float4 pos [[position]];
    float2 uv;
    float4 col;
};

vertex PhareBloomOut phareBloomVS(uint vid [[vertex_id]],
                                  uint iid [[instance_id]],
                                  constant PhareGPU &u [[buffer(1)]]) {
    /* 6 couches : cœur, couronne, brume, 2 stries anamorphiques, 1 verticale. */
    float2 corners[6] = {
        float2(-1.0, -1.0), float2( 1.0, -1.0), float2( 1.0,  1.0),
        float2(-1.0, -1.0), float2( 1.0,  1.0), float2(-1.0,  1.0)
    };
    float2 c = corners[vid % 6];

    float3 origin = u.origin.xyz;
    float3 eye = u.camera.xyz;
    float3 look = origin - eye;
    float dist = max(length(look), 0.2);
    look /= dist;
    float3 up = float3(0.0, 1.0, 0.0);
    if (abs(dot(look, up)) > 0.94) up = float3(0.0, 0.0, 1.0);
    float3 right = normalize(cross(up, look));
    up = normalize(cross(look, right));

    float glare = u.bloom.w;
    float radius = u.bloom.y * (1.0 + 0.85 * glare);
    float anam = u.bloom.z;
    float intens = u.bloom.x * (1.0 + 4.8 * glare) * u.screen.z;
    float3 base = u.color.rgb;
    float3 coreTint = float3(1.0, 0.97, 0.88);
    /* Teinte du faisceau et cœur du bloom : affichage. Hard as Fuck
       linéarise une fois. Léger et Moyen gardent le sRGB. */
    if (PHARE_HARD > 0) {
        base = pow(max(base, float3(0.0)), float3(2.2));
        coreTint = pow(max(coreTint, float3(0.0)), float3(2.2));
    }
    /* Constantes chaudes du bloom : affichage. Hard as Fuck linéarise
       une fois avant chaque mix. base et coreTint sont déjà linéaires.
       Léger et Moyen gardent le sRGB. */
    float3 warmHi = float3(1.0, 0.98, 0.92);
    float3 hazeTint = float3(1.0, 0.75, 0.45);
    float3 streakTint = float3(1.0, 0.9, 0.7);
    if (PHARE_HARD > 0) {
        warmHi = pow(max(warmHi, float3(0.0)), float3(2.2));
        hazeTint = pow(max(hazeTint, float3(0.0)), float3(2.2));
        streakTint = pow(max(streakTint, float3(0.0)), float3(2.2));
    }
    float3 hot = mix(base, warmHi, 0.72);

    float2 scale = float2(radius);
    float3 tint = hot;
    float alpha = intens;
    if (iid == 0) {            /* Cœur très chaud, petit. */
        scale = float2(radius * 0.28);
        tint = coreTint;
        alpha *= 1.35;
    } else if (iid == 1) {     /* Couronne colorée. */
        scale = float2(radius * 1.05);
        tint = mix(hot, base, 0.45);
        alpha *= 0.55;
    } else if (iid == 2) {     /* Brume large. */
        scale = float2(radius * 2.35);
        tint = mix(base, hazeTint, 0.3);
        alpha *= 0.18;
    } else if (iid == 3) {     /* Strie anamorphique. */
        scale = float2(radius * anam * 1.15, radius * 0.11);
        tint = mix(hot, float3(1.0), 0.4);
        alpha *= 0.70;
    } else if (iid == 4) {     /* Strie plus longue et fine. */
        scale = float2(radius * anam * 2.1, radius * 0.055);
        tint = mix(base, streakTint, 0.5);
        alpha *= 0.28;
    } else {                   /* Croix verticale discrète. */
        scale = float2(radius * 0.10, radius * 1.65);
        tint = hot;
        alpha *= 0.22;
    }

    float3 world = origin + right * (c.x * scale.x) + up * (c.y * scale.y);
    /* Léger décalage vers la caméra pour rester devant la lanterne. */
    world -= look * 0.12;

    PhareBloomOut o;
    o.pos = u.viewProj * float4(world, 1.0);
    o.uv = c;
    o.col = float4(tint * alpha, 0.0);
    return o;
}

fragment float4 phareBloomPS(PhareBloomOut in [[stage_in]]) {
    float r = length(in.uv);
    /* Disque doux, plus piqué au centre (bloom « HDR » sur cible 8 bits). */
    float core = exp(-r * r * 4.8);
    float halo = exp(-r * r * 1.15) * 0.55;
    float ring = exp(-r * r * 0.45) * 0.18;
    float k = core + halo + ring;
    /* Garde les coins des stries (uv peut dépasser un cercle). */
    k *= 1.0 - smoothstep(0.92, 1.08, r);
    return float4(in.col.rgb * k, 0.0);
}
"""

/// 0 = pleine puissance, 1 = mode partie (réduit). Mis à jour une fois par image.
nonisolated(unsafe) var phareMatchMix: Float = 0
/* Écran de fin : atténuation de l'éblouissement quand le faisceau vise la caméra (Julien, 14 h 01). */
nonisolated(unsafe) var phareOverMix: Float = 0
nonisolated(unsafe) var phareFaceCut: Float = 1

final class SectionPhare: PongSection {
    let id = "06-phare"
    var replaces: Set<String> { [] }

    private var beamPipeline: MTLRenderPipelineState?
    private var bloomPipeline: MTLRenderPipelineState?
    private var cone: MTLBuffer?
    private var coneCount = 0
    private var ubufRing: RingBuffer?
    private var ubuf: MTLBuffer? { ubufRing?.current }
    private var setupOK = false

    func setup(_ k: SectionKit) -> Bool {
        let lib: MTLLibrary
        do {
            /* Marche volumétrique du faisceau : 12 / 22 / 48 pas selon le palier Graphismes. */
            let hard = GfxProfile.current.level == Int(PG_GFX_HARD) ? 1 : 0
            let src = phareShaderSrc
                .replacingOccurrences(of: "const int STEPS = 22;",
                                      with: "const int STEPS = \(GfxProfile.current.phareSteps);")
                .replacingOccurrences(of: "const int PHARE_HARD = 0;",
                                      with: "const int PHARE_HARD = \(hard);")
            lib = try k.device.makeLibrary(source: src, options: KrackheadM5Ceiling.compileOptions())
        } catch {
            fputs("Section 06-phare : nuanceurs Metal refusés : \(error)\n", stderr)
            return false
        }
        guard let vs = lib.makeFunction(name: "phareBeamVS"),
              let ps = lib.makeFunction(name: "phareBeamPS"),
              let bvs = lib.makeFunction(name: "phareBloomVS"),
              let bps = lib.makeFunction(name: "phareBloomPS") else {
            fputs("Section 06-phare : fonction Metal manquante\n", stderr)
            return false
        }

        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3
        vd.attributes[0].offset = 0
        vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3
        vd.attributes[1].offset = 12
        vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24

        func additive(_ d: MTLRenderPipelineDescriptor) {
            d.colorAttachments[0].pixelFormat = k.colorFormat
            d.depthAttachmentPixelFormat = k.depthFormat
            d.rasterSampleCount = k.sampleCount
            d.colorAttachments[0].isBlendingEnabled = true
            d.colorAttachments[0].sourceRGBBlendFactor = .one
            d.colorAttachments[0].destinationRGBBlendFactor = .one
            d.colorAttachments[0].sourceAlphaBlendFactor = .zero
            d.colorAttachments[0].destinationAlphaBlendFactor = .one
        }

        let beamDesc = MTLRenderPipelineDescriptor()
        beamDesc.vertexFunction = vs
        beamDesc.fragmentFunction = ps
        beamDesc.vertexDescriptor = vd
        beamDesc.label = "PhareBeam"
        additive(beamDesc)

        let bloomDesc = MTLRenderPipelineDescriptor()
        bloomDesc.vertexFunction = bvs
        bloomDesc.fragmentFunction = bps
        bloomDesc.label = "PhareBloom"
        additive(bloomDesc)

        do {
            beamPipeline = try k.device.makeRenderPipelineState(descriptor: beamDesc)
            bloomPipeline = try k.device.makeRenderPipelineState(descriptor: bloomDesc)
        } catch {
            fputs("Section 06-phare : pipeline Metal : \(error)\n", stderr)
            return false
        }

        let verts = Self.makeCone(sides: 24)
        coneCount = verts.count
        let bytes = verts.count * MemoryLayout<PhareVert>.stride
        guard MemoryLayout<PhareVert>.stride == 24,
              let cone = k.device.makeBuffer(length: bytes, options: .storageModeShared),
              let ubuf = RingBuffer(device: k.device, length: MemoryLayout<PhareGPU>.stride, label: "phare")
        else { return false }
        verts.withUnsafeBytes { raw in
            if let base = raw.baseAddress {
                cone.contents().copyMemory(from: base, byteCount: bytes)
            }
        }
        self.cone = cone
        self.ubufRing = ubuf
        setupOK = true
        return true
    }

    func append(_ b: inout SectionBatches, _ c: SectionContext) {
        guard setupOK else { return }
        let site = Self.site(arena: c.arena)
        let fromC = b.opaqueCubes.count
        let fromG = b.glow.count
        if site.hasTower {
            Self.appendTower(&b.opaqueCubes, &b.glow, c, site: site)
        }
        /* Lueurs de la lanterne dans le lot commun (en plus du bloom additif). */
        let lamp = Self.lantern(site)
        let col = Self.beamColor(c)
        let em = phareMatchMix * phareMatchMix * (3 - 2 * phareMatchMix)
        let pulse = (0.85 + 0.25 * c.beat) * (1 - em * 0.78) * phareFaceCut /* partie active : ~22 % ; fin : ≤ 30 % face caméra */
        b.glow.append(c.inst(c.trs(lamp.x, lamp.y, lamp.z, 1.6, 1.6, 1.6), col, 0.85 * pulse, glow: 2.2))
        b.glow.append(c.inst(c.trs(lamp.x, lamp.y, lamp.z, 3.4, 3.4, 3.4), col, 0.40 * pulse, glow: 1.6))
        /* Tache au sol si le faisceau touche le plancher. */
        if let hit = Self.groundHit(site: site, time: c.time) {
            let sx = 3.6 + 2.2 * hit.spread
            let sz = 1.6 + 1.1 * hit.spread
            b.glow.append(c.inst(c.trs(hit.p.x, 0.04, hit.p.z, sx, 0.08, sz, ry: hit.yaw),
                                 col, 0.28 * pulse * hit.strength, glow: 1.4))
        }
        c.place(&b.opaqueCubes, from: fromC)
        c.place(&b.glow, from: fromG)
        /* Filet de sécurité : on ne dépasse pas le budget de la section. */
        let used = (b.opaqueCubes.count - fromC) + (b.glow.count - fromG)
        let budget = GfxProfile.current.phareBudget
        if used > budget {
            let overflow = used - budget
            if overflow > 0 && b.glow.count - fromG >= overflow {
                b.glow.removeLast(overflow)
            }
        }
    }

    private var overSince: Float = -1
    func drawUI(_ ui: inout [UIVert], _ c: SectionContext) {
        /* Flash plein écran doux à la victoire : couleurs du drapeau, 2,5 Hz (max 3 Hz), 6 s puis arrêt. */
        guard c.phase == PG_PHASE_OVER, c.arena >= 0, Int(c.bv.winner) == Int(pg_human_side(c.game)) else { overSince = -1; return }
        if overSince < 0 || c.time < overSince { overSince = c.time }
        let el = c.time - overSince
        if el > 6 { return }
        let pal = PongFlagPalette.colors(c.arena)
        let k = Int(floor(c.time * 2.5))
        let on = (c.time * 2.5 - floor(c.time * 2.5)) < 0.5
        if !on { return }
        let col = pal[max(0, k % max(pal.count, 1))]
        let a: Float = 0.10 * (1 - el / 6)
        let uv = SIMD2<Float>(-1, -1), W = c.screen.x, H = c.screen.y
        let cc = SIMD4<Float>(col, a)
        for p in [SIMD2<Float>(0, 0), SIMD2<Float>(W, 0), SIMD2<Float>(W, H), SIMD2<Float>(0, 0), SIMD2<Float>(W, H), SIMD2<Float>(0, H)] {
            ui.append(UIVert(pos: p, uv: uv, col: cc))
        }
    }

    func drawAdditive(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        guard setupOK,
              let beamPipeline, let bloomPipeline, let cone, let ubuf else { return }
        var gpu = Self.uniforms(c)
        ubuf.contents().copyMemory(from: &gpu, byteCount: MemoryLayout<PhareGPU>.stride)

        enc.setCullMode(.front) /* faces arrière : marche depuis la caméra jusqu'à la sortie */
        enc.setRenderPipelineState(beamPipeline)
        enc.setVertexBuffer(cone, offset: 0, index: 0)
        enc.setVertexBuffer(ubuf, offset: 0, index: 1)
        enc.setFragmentBuffer(ubuf, offset: 0, index: 1)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: coneCount)

        enc.setCullMode(.none)
        enc.setRenderPipelineState(bloomPipeline)
        enc.setVertexBuffer(ubuf, offset: 0, index: 1)
        enc.setFragmentBuffer(ubuf, offset: 0, index: 1)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: 6)
    }

    // MARK: placement

    private struct PhareSite {
        var x, z, height: Float
        var band: SIMD3<Float>
        var hasTower: Bool
    }

    /// Positions calées sur RegionScenery.lighthouse pour les 3 arènes déjà équipées.
    private static func site(arena: Int) -> PhareSite {
        let red = SIMD3<Float>(0.85, 0.12, 0.10)
        switch arena {
        case 23: /* Nouvelle-Écosse : phare existant */
            return PhareSite(x: -3, z: -16, height: 9, band: red, hasTower: false)
        case 24: /* Nouveau-Brunswick */
            return PhareSite(x: 13, z: -16, height: 6, band: SIMD3<Float>(0.85, 0.2, 0.15), hasTower: false)
        case 26: /* Terre-Neuve-et-Labrador */
            return PhareSite(x: 11, z: -16, height: 8, band: red, hasTower: false)
        case 2:  /* Californie : à droite, derrière le pont */
            return PhareSite(x: 15.6, z: -19.5, height: 10, band: red, hasTower: true)
        case 4:  /* Floride */
            return PhareSite(x: 15.4, z: -19.2, height: 9, band: SIMD3<Float>(0.9, 0.25, 0.2), hasTower: true)
        default:
            return PhareSite(x: 16.6, z: -20.5, height: 10, band: red, hasTower: true)
        }
    }

    /// Centre de la lanterne — même formule que RegionScenery (boîte à y = h*0.8, hauteur 0,55).
    private static func lantern(_ s: PhareSite) -> SIMD3<Float> {
        SIMD3<Float>(s.x, s.height * 0.8 + 0.275, s.z)
    }

    private static func yaw(_ time: Float) -> Float { time * PhareParams.vitesse }

    private static func direction(time: Float) -> SIMD3<Float> {
        let a = yaw(time)
        let p = PhareParams.pitch
        let cp = cos(p)
        return simd_normalize(SIMD3<Float>(cos(a) * cp, sin(p), sin(a) * cp))
    }

    private static func mix3(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> {
        a + (b - a) * t
    }

    private static func beamColor(_ c: SectionContext) -> SIMD3<Float> {
        /* Victoire / fin de partie : stroboscope aux couleurs du drapeau de l'arène
         * (même palette que la table, PongFlagPalette), 2,5 changements par seconde (< 3 Hz). */
        if c.phase == PG_PHASE_OVER && c.arena >= 0 && Int(c.bv.winner) == Int(pg_human_side(c.game)) {
            let pal = PongFlagPalette.colors(c.arena)
            let i = Int(floor(c.time * 2.5)) % max(pal.count, 1)
            return pal[max(0, i)]
        }
        let warm = SIMD3<Float>(1.0, 0.90, 0.58)
        let acc = c.accent
        switch c.world {
        case Int(PG_WORLD_ESPACE):
            return mix3(SIMD3<Float>(0.75, 0.88, 1.0), acc, 0.25)
        case Int(PG_WORLD_PLAGE):
            return mix3(SIMD3<Float>(1.0, 0.72, 0.38), acc, 0.2)
        case Int(PG_WORLD_NEON), Int(PG_WORLD_DISCO):
            return mix3(warm, acc, 0.45)
        case Int(PG_WORLD_RETRO):
            return mix3(SIMD3<Float>(1.0, 0.78, 0.45), c.accent2, 0.25)
        default:
            return mix3(warm, acc, 0.18)
        }
    }

    private static func coneModel(origin: SIMD3<Float>, dir: SIMD3<Float>,
                                  length: Float, halfAngle: Float) -> float4x4 {
        let z = simd_normalize(dir)
        var up = SIMD3<Float>(0, 1, 0)
        if abs(simd_dot(z, up)) > 0.95 { up = SIMD3<Float>(1, 0, 0) }
        let x = simd_normalize(simd_cross(up, z))
        let y = simd_cross(z, x)
        let r = length * tan(halfAngle) * 1.05
        return float4x4(SIMD4<Float>(x * r, 0),
                        SIMD4<Float>(y * r, 0),
                        SIMD4<Float>(z * length, 0),
                        SIMD4<Float>(origin, 1))
    }

    private static func uniforms(_ c: SectionContext) -> PhareGPU {
        var site = site(arena: c.arena)
        site.x += c.arenaOffsetX
        let lamp = lantern(site)
        let dir = direction(time: c.time)
        let col = beamColor(c)
        /* Éblouissement : le faisceau pointe vers la caméra. */
        let toEye = simd_normalize(c.eye - lamp)
        let glareRaw = pow(max(0, simd_dot(dir, toEye)), 7.0)
        /* Demande de Julien : pleine puissance au démarrage / menu / pause / fin de partie ;
         * pendant une partie active (PG_PHASE_PLAY), faisceau + bloom + éblouissement à ~22 %,
         * avec une transition douce d'environ 1 s dans les deux sens. */
        let target: Float = c.phase == PG_PHASE_PLAY ? 1 : 0
        let step = min(max(c.dt, 0), 0.1) / 1.0
        if phareMatchMix < target { phareMatchMix = min(target, phareMatchMix + step) }
        else if phareMatchMix > target { phareMatchMix = max(target, phareMatchMix - step) }
        let e = phareMatchMix * phareMatchMix * (3 - 2 * phareMatchMix)
        let k: Float = 1 - e * (1 - 0.22)
        /* Fin de match : quand le faisceau balaie la caméra, éblouissement, bloom et halo plafonnés à ~30 %
         * (le stroboscope aux couleurs du drapeau reste, c'est la couleur du faisceau). Transition ~0,4 s. */
        let overT: Float = c.phase == PG_PHASE_OVER ? 1 : 0
        let st2 = min(max(c.dt, 0), 0.1) / 0.4
        if phareOverMix < overT { phareOverMix = min(overT, phareOverMix + st2) } else { phareOverMix = max(overT, phareOverMix - st2) }
        let facing = min(1, pow(max(0, simd_dot(dir, toEye)), 2.0) * 1.6)   /* large : dès que le cône approche */
        let cut = 1 - phareOverMix * facing * 0.7                           /* 1 → 0,3 face caméra */
        phareFaceCut = cut
        let glare = glareRaw * k * (1 - phareOverMix * 0.7)                 /* éblouissement ≤ 30 % à l'écran de fin */
        let kB = k * cut, kF = k * (1 - phareOverMix * facing * 0.45)
        return PhareGPU(
            viewProj: c.viewProj,
            model: coneModel(origin: lamp, dir: dir, length: PhareParams.longueur, halfAngle: PhareParams.demiAngle),
            camera: SIMD4<Float>(c.eye, 1),
            origin: SIMD4<Float>(lamp, PhareParams.demiAngle),
            dirLen: SIMD4<Float>(dir, PhareParams.longueur),
            color: SIMD4<Float>(col, PhareParams.intensiteFaisceau * kF),
            params: SIMD4<Float>(PhareParams.densite, PhareParams.phaseG, c.time, PhareParams.poussiere),
            bloom: SIMD4<Float>(PhareParams.intensiteBloom * kB, PhareParams.rayonBloom, PhareParams.anamorphique, glare),
            screen: SIMD4<Float>(c.screen.x, c.screen.y, max(c.arenaAlpha, 0), c.beat)
        )
    }

    private struct PhareHit {
        var p: SIMD3<Float>
        var yaw: Float
        var spread: Float
        var strength: Float
    }

    private static func groundHit(site: PhareSite, time: Float) -> PhareHit? {
        let lamp = lantern(site)
        let dir = direction(time: time)
        guard dir.y < -0.02 else { return nil }
        let t = -lamp.y / dir.y
        guard t > 0.8 && t < PhareParams.longueur * 0.95 else { return nil }
        let p = lamp + dir * t
        let spread = t / PhareParams.longueur
        let strength = 1.0 / (1.0 + 0.02 * t * t)
        return PhareHit(p: p, yaw: yaw(time), spread: spread, strength: strength)
    }

    /// Tour procédurale, même silhouette que RegionScenery.lighthouse (bandes + lanterne).
    private static func appendTower(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                                    _ c: SectionContext, site: PhareSite) {
        let x = site.x, z = site.z, h = site.height
        let white = SIMD3<Float>(0.95, 0.95, 0.95)
        let band = site.band
        cubes.append(c.inst(c.trs(x, 0, z, 1.0, h * 0.35, 1.0), white, 1, glow: 0.04))
        cubes.append(c.inst(c.trs(x, h * 0.35, z, 0.85, h * 0.2, 0.85), band, 1, glow: 0.05))
        cubes.append(c.inst(c.trs(x, h * 0.55, z, 0.75, h * 0.25, 0.75), white, 1, glow: 0.04))
        /* Lanterne chaude. */
        cubes.append(c.inst(c.trs(x, h * 0.8, z, 0.7, 0.55, 0.7), SIMD3<Float>(1, 0.9, 0.5), 1, glow: 1.6))
        cubes.append(c.inst(c.trs(x, h * 0.8 + 0.55, z, 0.9, 0.2, 0.9), band, 1, glow: 0.08))
        /* Petite galerie et porte. */
        cubes.append(c.inst(c.trs(x, h * 0.8 - 0.06, z, 1.05, 0.07, 1.05), SIMD3<Float>(0.25, 0.22, 0.2), 1))
        cubes.append(c.inst(c.trs(x, 0, z + 0.52, 0.22, 0.55, 0.06), SIMD3<Float>(0.22, 0.14, 0.08), 1))
    }

    /// Sommet + normale, compact (24 octets) pour le descripteur Metal.
    private struct PhareVert {
        var px, py, pz, nx, ny, nz: Float
        init(_ p: SIMD3<Float>, _ n: SIMD3<Float>) {
            px = p.x; py = p.y; pz = p.z
            nx = n.x; ny = n.y; nz = n.z
        }
    }

    /// Cône unitaire le long de +Z : sommet à l'origine, rayon 1 à z = 1.
    private static func makeCone(sides: Int) -> [PhareVert] {
        var v: [PhareVert] = []
        v.reserveCapacity(sides * 6)
        let apex = SIMD3<Float>(0, 0, 0)
        for i in 0..<sides {
            let a0 = Float(i) / Float(sides) * 2 * Float.pi
            let a1 = Float(i + 1) / Float(sides) * 2 * Float.pi
            let p0 = SIMD3<Float>(cos(a0), sin(a0), 1)
            let p1 = SIMD3<Float>(cos(a1), sin(a1), 1)
            var n = simd_cross(p0 - apex, p1 - apex)
            let nl = simd_length(n)
            if nl > 1e-8 { n /= nl } else { n = SIMD3<Float>(0, 0, -1) }
            v.append(PhareVert(apex, n))
            v.append(PhareVert(p0, n))
            v.append(PhareVert(p1, n))
            let nz = SIMD3<Float>(0, 0, 1)
            let pc = SIMD3<Float>(0, 0, 1)
            v.append(PhareVert(pc, nz))
            v.append(PhareVert(p1, nz))
            v.append(PhareVert(p0, nz))
        }
        return v
    }
}
