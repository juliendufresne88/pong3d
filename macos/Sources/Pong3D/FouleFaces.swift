import CPong3D
import Foundation
import Metal
import simd

/// Tampon de visages (un `PgFaceGPU` par siège), envoyé une fois par salle.
/// Les trois tranches suivent `FrameRing` : on ne réécrit une tranche que lorsque
/// le GPU l'a rendue, et seulement si la salle a changé. Chaque image n'écrit
/// que les 32 octets de la balle et de la ferveur.
enum FouleFaceShader {
    static let metal = """
struct FouleFaceGPU {
    float skin_r, skin_g, skin_b, age;
    float hair_r, hair_g, hair_b, hair_style;
    float face_w, jaw, cheek, ear;
    float nose_w, nose_h, nose_bridge, nostril;
    float eye_size, eye_gap, eye_tilt, pupil;
    float brow_shape, brow_thick, brow_dense, brow_shift;
    float mouth_w, lip_full, lip_gloss, expression;
    float lip_r, lip_g, lip_b, beard;
    float iris_r, iris_g, iris_b, glasses;
    float hair_len, accessory, phase, seed;
};

static float3 fouleN(float3 n) {
    float l2 = dot(n, n);
    return l2 > 1e-8 ? n * rsqrt(l2) : float3(0.0, 1.0, 0.0);
}
static float fouleBand(float e, float k) {
    return 1.0 - smoothstep(0.0, 0.55, abs(e - k));
}
static float fouleSq(float x) { return x * x; }

static float4 fouleLit(float3 base, float3 nrm, float rough, float glow, float lipGloss, VOut i, constant Uniforms &u, texture2d<float> envMap) {
    /* Peau, lèvres et iris arrivent en affichage. Hard as Fuck linéarise une fois. */
    if (u.cc0.z > 0.5) {
        base = pow(max(base, float3(0.0)), float3(2.2));
    }
    float3 n = fouleN(nrm);
    float3 v = fouleN(u.camera.xyz - i.world);
    float3 l = fouleN(u.light.xyz);
    float ndl = dot(n, l);
    float wrap = saturate(ndl * 0.42 + 0.58);
    float ndv = saturate(dot(n, v));
    float3 h = fouleN(l + v);
    float ndh = saturate(dot(n, h));
    rough = clamp(rough, 0.05, 0.95);
    float a2 = rough * rough;
    float den = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159265 * den * den, 1e-4);
    float kk = rough + 1.0;
    kk = (kk * kk) * 0.125;
    float Gv = ndv / max(ndv * (1.0 - kk) + kk, 1e-4);
    float Gl = saturate(ndl) / max(saturate(ndl) * (1.0 - kk) + kk, 1e-4);
    float3 f0 = mix(float3(0.04), base, saturate(0.06 + lipGloss * 0.5));
    float fres = pow(saturate(1.0 - ndv), 5.0);
    /* Couleur de lumière (pal.light ou teinte d'intro) : affichage.
       Hard as Fuck linéarise une fois. lightColor.w reste. Léger et Moyen gardent le sRGB. */
    float3 lc = u.lightColor.rgb;
    if (u.cc0.z > 0.5) lc = pow(max(lc, float3(0.0)), float3(2.2));
    float3 spec = (f0 + (1.0 - f0) * fres) * (D * Gv * Gl * (0.12 + lipGloss * 0.62)) * lc;
    float rim = pow(saturate(1.0 - ndv), 2.4);
    float amb = max(u.params.x, 0.34);
    /* Fond et accent d'éclairage : affichage. Hard as Fuck linéarise une fois.
       La peau et le brouillard sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 bot = u.bgBottom.rgb, top = u.bgTop.rgb, acc = u.accent.rgb;
    if (u.cc0.z > 0.5) {
        bot = pow(max(bot, float3(0.0)), float3(2.2));
        top = pow(max(top, float3(0.0)), float3(2.2));
        acc = pow(max(acc, float3(0.0)), float3(2.2));
    }
    float3 hemi = mix(bot, top, n.y * 0.5 + 0.5);
    float fillL = saturate(dot(n, fouleN(v + float3(0.0, 0.8, 0.0)))) * 0.22;
    float back = saturate(-ndl * 0.45 + 0.28);
    /* Diffusion de peau du visage : teinte d'affichage. Hard as Fuck
       linéarise une fois avant le produit. base est déjà linéaire.
       Léger et Moyen gardent le sRGB. */
    float3 scatterTint = float3(1.08, 0.46, 0.34);
    if (u.cc0.z > 0.5) scatterTint = pow(max(scatterTint, float3(0.0)), float3(2.2));
    float3 scatter = base * scatterTint;
    float3 diff = base * (amb * (0.70 + 1.00 * hemi) + lc * wrap * (1.0 - amb * 0.5) + lc * fillL);
    float3 col = diff + scatter * back * 0.50 + spec
               + rim * 0.20 * mix(base, acc, 0.35)
               + base * glow * 0.30;
    if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
        float3 refl = reflect(-v, n);
        float lod = rough * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        float3 env = envMap.sample(equirectSampler16, equirectUV(refl), level(lod)).rgb;
        col += env * f0 * (1.0 - rough) * (0.18 + fres * 0.28);
    }
    float d = length(u.camera.xyz - i.world);
    float fog = saturate(1.0 - exp(-u.fog.w * max(d - 6.0, 0.0)));
    /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
       La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
    float3 fogC = u.fog.rgb;
    if (u.cc0.z > 0.5) fogC = pow(max(fogC, float3(0.0)), float3(2.2));
    col = mix(col, fogC, fog * (1.0 - saturate(glow * 0.85)));
    return float4(max(col, float3(0.0)), i.color.a);
}

static float4 fouleFaceShade(VOut i, constant Uniforms &u, const device FouleFaceGPU *faces, constant float4 *frame, texture2d<float> envMap) {
    int count = int(frame[1].x + 0.5);
    int idx = int(i.extra.w) - 1;
    if (idx < 0 || idx >= count) return fouleLit(i.color.rgb, i.nrm, 0.5, i.extra.x, 0.0, i, u, envMap);
    FouleFaceGPU f = faces[idx];
    float lodTag = i.extra.y;
    float child = step(10.0, lodTag);
    float lod = lodTag - child * 20.0;
    float dist = length(u.camera.xyz - i.world);
    float detail = lod < 0.5 ? 2.0 : (lod < 3.5 ? 1.0 : 0.0);
    if (dist < 9.0) detail = 2.0;
    else if (u.cc0.y > 0.5 && detail < 1.0) detail = 1.0;

    float3 n = fouleN(i.nrm);
    float2 p = float2(n.z, n.y);
    float fw = clamp(f.face_w, 0.0, 1.0);
    float jaw = clamp(f.jaw, 0.0, 1.0);
    float cheek = clamp(f.cheek, 0.0, 1.0);
    p.x *= 1.0 / (0.86 + fw * 0.28);
    p.x *= 1.0 + saturate(-p.y) * (0.15 - jaw * 0.28);
    p.x /= 1.0 + cheek * 0.08 * exp(-p.y * p.y * 10.0);

    float age = child > 0.5 ? 0.04 : clamp(f.age, 0.0, 1.0);
    float beard = child > 0.5 ? 0.0 : f.beard;
    float glasses = child > 0.5 ? 0.0 : f.glasses;
    float eyeSize = clamp(f.eye_size, 0.0, 1.0) * (child > 0.5 ? 1.12 : 1.0);
    float3 base = float3(f.skin_r, f.skin_g, f.skin_b);
    float3 hair = float3(f.hair_r, f.hair_g, f.hair_b);
    float3 lip = float3(f.lip_r, f.lip_g, f.lip_b);

    float tim = u.params.y;
    float wob = 0.5 + 0.5 * sin(tim * (1.7 + f.expression * 0.22) + f.phase);
    float amp = 0.28 + 0.52 * wob;
    amp = max(amp, saturate(frame[0].w) * (0.40 + 0.60 * (0.5 + 0.5 * sin(tim * 6.0 + f.phase))));
    float e = f.expression;
    float kCheer = fouleBand(e, 0.0);
    float kShout = fouleBand(e, 1.0);
    float kLaugh = fouleBand(e, 2.0);
    float kTense = fouleBand(e, 3.0);
    float kSmile = fouleBand(e, 4.0);
    float kFocus = fouleBand(e, 5.0);
    float kAwe = fouleBand(e, 6.0);
    float open = amp * (0.65 * kCheer + 1.0 * kShout + 0.9 * kLaugh + 0.35 * kAwe);
    float smile = amp * (0.75 * kCheer + 0.2 * kShout + 1.0 * kLaugh + 0.9 * kSmile);
    float tense = amp * (kTense + 0.55 * kFocus);
    float wide = amp * (0.45 * kCheer + 0.25 * kShout + 0.85 * kAwe);
    float squint = amp * (0.85 * kLaugh + 0.6 * kSmile + 0.2 * kTense);
    float browUp = amp * (0.7 * kCheer + 0.45 * kAwe + 0.35 * kShout);
    float browDn = amp * (0.85 * kTense + 0.4 * kFocus);

    float3 toB = frame[0].xyz - i.world;
    float2 look = float2(toB.z, toB.y);
    look = clamp(look / max(length(look), 0.4), float2(-1.0), float2(1.0)) * 0.05 * saturate(toB.x * 0.15 + 0.3);

    float eyeY = 0.10 + f.eye_tilt * 0.06 + wide * 0.012 - squint * 0.01;
    float gap = 0.18 + f.eye_gap * 0.12;
    float eyeR = (0.052 + eyeSize * 0.034) * (1.0 + wide * 0.14 - squint * 0.30);
    float2 el = p - float2(-gap, eyeY) - look;
    float2 er = p - float2(gap, eyeY) - look;
    float sockR = max(eyeR * eyeR * 2.6, 1e-4);
    float socket = max(exp(-dot(el, el) / sockR), exp(-dot(er, er) / sockR));

    float2 nc = p - float2(0.0, 0.02 + f.nose_h * 0.06);
    float2 ns = float2(0.055 + f.nose_w * 0.07, 0.12 + f.nose_h * 0.08);
    float nose = exp(-(nc.x * nc.x) / (ns.x * ns.x) - (nc.y * nc.y) / (ns.y * ns.y));
    float nDist = abs(abs(p.x) - (0.035 + f.nostril * 0.02));
    float nostril = exp(-nDist * nDist / 0.0009 - (p.y + 0.02) * (p.y + 0.02) / 0.0016);

    float mouthY = -0.28 - f.lip_full * 0.04 + smile * 0.02 - tense * 0.012;
    mouthY += smile * p.x * p.x * 1.6;
    float mw = 0.09 + f.mouth_w * 0.08 + open * 0.03;
    float mh = 0.028 + f.lip_full * 0.02 + open * 0.05;
    float2 mp = float2(p.x / mw, (p.y - mouthY) / mh);
    float lipM = smoothstep(1.15, 0.72, length(mp));
    float mouthHole = open * smoothstep(0.55, 0.12, length(float2(p.x / (mw * 0.7), (p.y - mouthY) / (0.012 + open * 0.05))));
    float corner = exp(-fouleSq(abs(p.x) - mw * 0.85) / 0.002 - fouleSq(p.y - mouthY) / 0.003);

    float browY = eyeY + 0.09 + f.brow_shape * 0.05 + browUp * 0.03 - browDn * 0.025;
    browY += abs(p.x) * (f.brow_shape - 0.45) * 0.12;
    float browBand = exp(-fouleSq(p.y - browY) / fouleSq(0.012 + f.brow_thick * 0.018));
    browBand *= smoothstep(gap + 0.14, gap * 0.15, abs(abs(p.x) - gap));
    float browBreak = crowdHash(float3(p * (8.0 + f.brow_dense * 6.0), f.seed));
    browBand *= mix(0.35, 1.0, smoothstep(0.15, 0.75, browBreak + f.brow_dense * 0.45));

    if (detail > 0.5) {
        float pore = crowdHash(float3(floor(p * (46.0 + f.seed * 10.0)), f.seed));
        base *= 0.93 + 0.09 * pore;
        if (detail > 1.5) {
            float pore2 = crowdHash(float3(floor(p * 92.0 + 3.1), f.seed + 2.0));
            base *= 0.96 + 0.05 * pore2;
        }
        float fore = abs(sin((p.y - 0.28) * (26.0 + age * 18.0)));
        fore *= smoothstep(0.22, 0.40, p.y) * smoothstep(0.55, 0.15, abs(p.x));
        fore *= age * (0.40 + browUp);
        float2 crowC = float2(gap + eyeR * 1.35, eyeY);
        float crowD = length(float2(abs(p.x), p.y) - crowC);
        float crow = abs(sin(crowD * 42.0)) * exp(-crowD * crowD / 0.012);
        crow *= age * (0.25 + squint + smile);
        float naso = exp(-fouleSq(abs(p.x) - (0.06 + f.nose_w * 0.04 + saturate(-p.y) * 0.08)) / 0.0022);
        naso *= smoothstep(0.06, -0.12, p.y) * smoothstep(-0.48, -0.12, p.y) * age * (0.35 + smile * 0.45);
        base *= 1.0 - 0.32 * saturate(fore * 0.65 + crow + naso);
    }

    float ao = 1.0;
    ao *= mix(1.0, 0.36, saturate(socket));
    ao *= mix(1.0, 0.48, saturate(nostril) * (detail > 0.5 ? 1.0 : 0.6));
    ao *= mix(1.0, 0.60, saturate(corner) * 0.75);
    base *= ao;

    float eyeL = smoothstep(eyeR, eyeR * 0.84, length(el));
    float eyeRt = smoothstep(eyeR, eyeR * 0.84, length(er));
    base = mix(base, float3(0.93, 0.91, 0.88), max(eyeL, eyeRt) * 0.96);
    float irisR = eyeR * (0.46 + f.pupil * 0.1);
    float iL = smoothstep(irisR, irisR * 0.78, length(el));
    float iR = smoothstep(irisR, irisR * 0.78, length(er));
    base = mix(base, float3(f.iris_r, f.iris_g, f.iris_b), max(iL, iR));
    float pup = irisR * (0.40 + f.pupil * 0.22);
    base = mix(base, float3(0.02, 0.015, 0.012), max(smoothstep(pup, pup * 0.65, length(el)), smoothstep(pup, pup * 0.65, length(er))));

    if (detail > 1.5) {
        float arcL = exp(-fouleSq(length(el) - eyeR * 0.96) / (eyeR * eyeR * 0.07)) * smoothstep(0.0, 0.02, el.y);
        float arcR = exp(-fouleSq(length(er) - eyeR * 0.96) / (eyeR * eyeR * 0.07)) * smoothstep(0.0, 0.02, er.y);
        base = mix(base, hair * 0.22, saturate(arcL + arcR));
    }
    base = mix(base, hair * (0.72 + f.brow_shift * 0.25), saturate(browBand));
    base = mix(base, lip, lipM * (1.0 - mouthHole));
    base = mix(base, float3(0.05, 0.018, 0.016), saturate(mouthHole));

    if (beard > 0.5 && beard < 1.5) {
        float zone = smoothstep(0.06, -0.08, p.y);
        float st = crowdHash(float3(floor(p * 38.0), f.seed + 5.0));
        base = mix(base, base * (0.52 + 0.22 * st), zone * 0.7);
    } else if (beard >= 1.5 && beard < 2.5) {
        base = mix(base, hair, smoothstep(0.04, -0.22, p.y) * 0.84);
    } else if (beard >= 2.5 && beard < 3.5) {
        base = mix(base, hair, smoothstep(0.14, -0.12, p.y) * 0.93);
    } else if (beard >= 3.5 && beard < 4.5) {
        float m = exp(-fouleSq(p.y - mouthY - 0.035) / 0.004) * smoothstep(mw, mw * 0.15, abs(p.x));
        base = mix(base, hair, saturate(m));
    } else if (beard >= 4.5) {
        float m = exp(-fouleSq(p.y - mouthY - 0.03) / 0.003) * smoothstep(mw * 0.65, 0.0, abs(p.x));
        float chin = exp(-fouleSq(p.y + 0.48) / 0.018) * smoothstep(0.18, 0.02, abs(p.x));
        base = mix(base, hair, saturate(max(m, chin)));
    }

    float hairline = smoothstep(0.40 - f.hair_len * 0.08, 0.64, p.y + f.hair_style * 0.012);
    if (f.hair_style > 3.5) hairline *= 0.2;
    base = mix(base, hair, hairline * (0.40 + f.hair_len * 0.55));
    float blush = exp(-fouleSq(abs(p.x) - 0.32) / 0.02 - fouleSq(p.y - 0.02) / 0.03);
    base += float3(0.08, 0.02, 0.016) * blush * (0.22 + cheek * 0.35) * (1.0 - age * 0.45);

    float earX = 0.96 + f.ear * 0.1;
    float ear = exp(-fouleSq(abs(p.x) - earX) / 0.012 - fouleSq(p.y - 0.02) / 0.045);
    base = mix(base, base * float3(0.82, 0.70, 0.66), saturate(ear) * (detail > 0.5 ? 0.7 : 0.35));

    float gmask = 0.0;
    if (glasses > 0.5) {
        float rad = eyeR * (glasses > 2.5 ? 1.4 : 1.65);
        float frameW = smoothstep(0.02, 0.004, min(abs(length(el) - rad), abs(length(er) - rad)));
        float bridge = smoothstep(0.012, 0.0, abs(p.y - eyeY)) * smoothstep(gap * 0.85, 0.0, abs(p.x));
        gmask = saturate(frameW + bridge);
        if (glasses > 2.5) {
            float lens = max(smoothstep(rad, rad * 0.88, length(el)), smoothstep(rad, rad * 0.88, length(er)));
            base = mix(base, base * float3(0.22, 0.24, 0.28), lens * 0.78);
        }
        base = mix(base, float3(0.04, 0.04, 0.05), gmask * 0.92);
    }
    if (detail > 0.5 && f.accessory > 0.5 && f.accessory < 1.5) {
        float gem = exp(-fouleSq(abs(p.x) - earX) / 0.0014 - fouleSq(p.y + 0.12) / 0.0014);
        base = mix(base, float3(0.9, 0.84, 0.5), saturate(gem));
    }

    float rough = detail > 0.5 ? mix(0.44, 0.68, crowdHash(float3(p * 18.0, f.seed))) : 0.55;
    rough = mix(rough, 0.18, lipM * f.lip_gloss);
    rough = mix(rough, 0.10, max(eyeL, eyeRt));
    float3 nFace = n;
    if (detail > 0.5) {
        float p0 = crowdHash(float3(p * 58.0, f.seed));
        float px = crowdHash(float3(p * 58.0 + float2(0.03, 0.0), f.seed));
        float py = crowdHash(float3(p * 58.0 + float2(0.0, 0.03), f.seed));
        float poreAmp = detail > 1.5 ? 0.24 : 0.12;
        nFace = fouleN(n + float3(nose * (0.42 + f.nose_bridge * 0.4) - socket * 0.5 - nostril * 0.28 + lipM * 0.08,
                                  (py - p0) * poreAmp + lipM * f.lip_full * 0.12,
                                  (p0 - px) * poreAmp));
    }
    float4 col = fouleLit(base, nFace, rough, i.extra.x, lipM * f.lip_gloss, i, u, envMap);
    if (detail > 0.5) {
        float2 catchC = float2(-0.32, 0.38) * eyeR;
        float cL = exp(-dot(el - catchC, el - catchC) / max(eyeR * eyeR * 0.045, 1e-5));
        float cR = exp(-dot(er - catchC, er - catchC) / max(eyeR * eyeR * 0.045, 1e-5));
        float eyeCatch = saturate(cL + cR) * (0.55 + 0.45 * saturate(dot(fouleN(u.light.xyz), nFace)));
        float3 catchTint = float3(1.42, 1.38, 1.32);
        float3 lipHi = lip;
        float3 glassTint = float3(0.55, 0.62, 0.7);
        if (u.cc0.z > 0.5) {
            lipHi = pow(max(lipHi, float3(0.0)), float3(2.2));
            glassTint = pow(max(glassTint, float3(0.0)), float3(2.2));
        }
        col.rgb += catchTint * eyeCatch;
        /* Reflet des lèvres : teinte d'affichage. Hard as Fuck linéarise une fois.
           lipHi est déjà linéaire. catchTint reste. Léger et Moyen gardent le sRGB. */
        float3 lipTint = float3(0.22, 0.08, 0.06);
        if (u.cc0.z > 0.5) lipTint = pow(max(lipTint, float3(0.0)), float3(2.2));
        col.rgb += lipHi * lipM * f.lip_gloss * lipTint;
        /* Même couleur de lumière d'affichage. Hard as Fuck linéarise une fois. */
        float3 lcG = u.lightColor.rgb;
        if (u.cc0.z > 0.5) lcG = pow(max(lcG, float3(0.0)), float3(2.2));
        if (glasses > 0.5) col.rgb += glassTint * gmask * 0.18 * lcG;
    }
    return col;
}

"""
}

enum FouleFaceBank {
    nonisolated(unsafe) private static var master: MTLBuffer?
    nonisolated(unsafe) private static var gpuBuffers: [MTLBuffer] = []
    nonisolated(unsafe) private static var frameBuffers: [MTLBuffer] = []
    nonisolated(unsafe) private static var slotGen: [UInt32] = []
    nonisolated(unsafe) private static var generation: UInt32 = 1
    nonisolated(unsafe) static var count: Int = 0
    nonisolated(unsafe) static var drive: Float = 0

    static var ready: Bool { master != nil && gpuBuffers.count == FrameRing.count }

    static func prepare(_ device: MTLDevice) {
        if ready { return }
        let coreSeats = max(1, Int(pg_face_seats_per_arena()))
        let n = GfxProfile.current.crowdFullDetail ? max(coreSeats, KrackheadCrowdCeiling.seatCount) : coreSeats
        let bytes = n * MemoryLayout<PgFaceGPU>.size
        var faces: [MTLBuffer] = []
        var frames: [MTLBuffer] = []
        faces.reserveCapacity(FrameRing.count)
        frames.reserveCapacity(FrameRing.count)
        for i in 0..<FrameRing.count {
            guard let fb = device.makeBuffer(length: bytes, options: .storageModeShared),
                  let fr = device.makeBuffer(length: 32, options: .storageModeShared) else { return }
            fb.label = "FouleFaces#\(i)"
            fr.label = "FouleFaceFrame#\(i)"
            memset(fb.contents(), 0, bytes)
            faces.append(fb)
            frames.append(fr)
        }
        guard let master = device.makeBuffer(length: bytes, options: .storageModeShared) else { return }
        master.label = "FouleFacesMaster"
        memset(master.contents(), 0, bytes)
        self.master = master
        gpuBuffers = faces
        frameBuffers = frames
        slotGen = Array(repeating: 0, count: FrameRing.count)
    }

    static func resetCount() { count = 0 }

    static func store(seat: Int, _ gpu: PgFaceGPU) {
        guard let master, seat >= 0 else { return }
        var g = gpu
        master.contents().advanced(by: seat * MemoryLayout<PgFaceGPU>.size).copyMemory(from: &g, byteCount: MemoryLayout<PgFaceGPU>.size)
        if seat + 1 > count { count = seat + 1 }
    }

    static func commit() {
        generation &+= 1
        if generation == 0 { generation = 1 }
    }

    static func bind(_ enc: MTLRenderCommandEncoder, ball: SIMD3<Float>) {
        guard ready, let master else { return }
        let slot = FrameRing.slot
        if slot < slotGen.count && slotGen[slot] != generation {
            let bytes = master.length
            gpuBuffers[slot].contents().copyMemory(from: master.contents(), byteCount: bytes)
            slotGen[slot] = generation
        }
        var ball4 = SIMD4<Float>(ball.x, ball.y, ball.z, drive)
        var info = SIMD4<Float>(Float(count), 0, 0, 0)
        let p = frameBuffers[slot].contents()
        p.copyMemory(from: &ball4, byteCount: 16)
        p.advanced(by: 16).copyMemory(from: &info, byteCount: 16)
        enc.setFragmentBuffer(gpuBuffers[slot], offset: 0, index: 3)
        enc.setFragmentBuffer(frameBuffers[slot], offset: 0, index: 4)
    }
}
