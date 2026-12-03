import Metal
import simd

// Krackhead Productions. Pong 3D Mac arm64.
// Blocs du personnage : cuir usé, cheveux en mèches, balle teintée par le pays.
// Hard as Fuck accélère le fouet des cheveux.
//
//   let n = OzzyBlocks.stamp(into: instances, cap: cap,
//       origin: SIMD3(bv.paddle_l.0, bv.paddle_l.1, bv.paddle_l.2),
//       country: "CAN", time: bv.time_sec, swing: fx.padL)
//   draw cube, instanceCount = n. La balle est le dernier cube (ou une sphère si tu coupes à n-1).

enum OzzyBlocks {
    static let tempo = "Hard as Fuck"
    static let whip: Float = 1.45

    struct Dye {
        var code: String
        var leather: SIMD3<Float>
        var ball: SIMD3<Float>
        var streak: SIMD3<Float>
    }

    static let dyes: [Dye] = [
        Dye(code: "CAN", leather: SIMD3(0.08, 0.07, 0.07), ball: SIMD3(0.85, 0.12, 0.14), streak: SIMD3(0.92, 0.92, 0.95)),
        Dye(code: "USA", leather: SIMD3(0.10, 0.08, 0.07), ball: SIMD3(0.15, 0.28, 0.72), streak: SIMD3(0.90, 0.90, 0.92)),
        Dye(code: "JPN", leather: SIMD3(0.07, 0.06, 0.06), ball: SIMD3(0.80, 0.08, 0.14), streak: SIMD3(0.75, 0.78, 0.82)),
        Dye(code: "BRA", leather: SIMD3(0.12, 0.08, 0.05), ball: SIMD3(0.95, 0.82, 0.12), streak: SIMD3(0.95, 0.95, 0.90)),
        Dye(code: "FRA", leather: SIMD3(0.09, 0.07, 0.08), ball: SIMD3(0.12, 0.28, 0.62), streak: SIMD3(0.88, 0.88, 0.92)),
        Dye(code: "SEN", leather: SIMD3(0.11, 0.07, 0.05), ball: SIMD3(0.10, 0.55, 0.22), streak: SIMD3(0.95, 0.84, 0.20)),
        Dye(code: "KOR", leather: SIMD3(0.08, 0.07, 0.08), ball: SIMD3(0.15, 0.32, 0.70), streak: SIMD3(0.93, 0.93, 0.95)),
        Dye(code: "MEX", leather: SIMD3(0.12, 0.07, 0.05), ball: SIMD3(0.10, 0.50, 0.22), streak: SIMD3(0.92, 0.90, 0.84))
    ]

    static func dye(_ code: String) -> Dye {
        dyes.first { $0.code == code } ?? dyes[0]
    }

    static func stamp(into buffer: MTLBuffer, cap: Int, origin o: SIMD3<Float>, country: String, time t: Float, swing: Float) -> Int {
        let raw = buffer.contents().bindMemory(to: GPUInstance.self, capacity: cap)
        let d = dye(country)
        let tint = krackheadBallTint(country)
        var n = 0
        let whipNow = sin(t * 7.5 * whip) * (0.08 + swing * 0.22)
        func box(_ x: Float, _ y: Float, _ z: Float, _ s: SIMD3<Float>, _ yaw: Float, _ rgb: SIMD3<Float>, _ glow: Float, _ kind: Float) {
            if n >= cap { return }
            let c = cos(yaw), sn = sin(yaw)
            var m = matrix_identity_float4x4
            m.columns.0 = SIMD4(c * s.x, 0, -sn * s.x, 0)
            m.columns.1 = SIMD4(0, s.y, 0, 0)
            m.columns.2 = SIMD4(sn * s.z, 0, c * s.z, 0)
            m.columns.3 = SIMD4(o.x + x, o.y + y, o.z + z, 1)
            raw[n] = GPUInstance(model: m, color: SIMD4(rgb, 1), extra: SIMD4(glow, kind, 0, 0))
            n += 1
        }
        // Cuir : veste, couture plus claire, éclat aux coudes.
        box(0, 0.42, 0, SIMD3(0.20, 0.26, 0.10), 0, d.leather, 0.12, 1)
        box(0, 0.50, 0.06, SIMD3(0.16, 0.04, 0.02), 0, d.leather * 1.35 + 0.05, 0.2, 1)
        box(-0.16, 0.38, 0, SIMD3(0.06, 0.18, 0.06), 0.3, d.leather * 0.85, 0.18, 1)
        box(0.16, 0.38, 0, SIMD3(0.06, 0.18, 0.06), -0.3, d.leather * 0.85, 0.18, 1)
        box(-0.20, 0.22, 0.02, SIMD3(0.045, 0.04, 0.045), 0, SIMD3(0.35, 0.28, 0.20), 0.35, 1)
        box(0.20, 0.22, 0.02, SIMD3(0.045, 0.04, 0.045), 0, SIMD3(0.35, 0.28, 0.20), 0.35, 1)
        // Jambes, bottes.
        box(-0.06, 0.12, 0, SIMD3(0.05, 0.14, 0.05), 0, SIMD3(0.06, 0.06, 0.07), 0.05, 0)
        box(0.06, 0.12, 0, SIMD3(0.05, 0.14, 0.05), 0, SIMD3(0.06, 0.06, 0.07), 0.05, 0)
        // Tête.
        box(0, 0.70, 0, SIMD3(0.09, 0.10, 0.08), 0, SIMD3(0.62, 0.48, 0.40), 0.05, 0)
        // Cheveux : mèches longues, une mèche argent, le fouet suit le swing.
        let strands: [(Float, Float, SIMD3<Float>)] = [
            (-0.05, 0.15, SIMD3(0.05, 0.05, 0.06)),
            (0.00, 0.00, SIMD3(0.04, 0.04, 0.05)),
            (0.05, -0.12, d.streak),
            (-0.02, 0.28, SIMD3(0.06, 0.05, 0.06)),
            (0.03, 0.22, SIMD3(0.05, 0.05, 0.05)),
            (0.00, 0.35, d.streak * 0.7)
        ]
        for (i, s) in strands.enumerated() {
            let lean = whipNow * Float(i + 1) * 0.35
            box(s.0 + lean, 0.84 - Float(i) * 0.045, -0.02, SIMD3(0.018, 0.07 + Float(i) * 0.012, 0.016), lean * 2, s.2, 0.22, 2)
        }
        // Balle du pays, devant la raquette.
        let by = 0.36 + 0.04 * sin(t * 5)
        box(0.35, by, 0.15, SIMD3(0.07, 0.07, 0.07), t * 2, tint, 0.45, 3)
        return n
    }

    static let shader = """
    fragment float4 ozzyPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
        float3 n = safeN(i.nrm);
        float3 l = safeN(u.light.xyz);
        float ndl = saturate(dot(n, l));
        float kind = i.extra.y;
        float3 base = i.color.rgb;
        if (kind > 2.5) {
            float3 spec = pow(saturate(dot(n, safeN(l + safeN(u.camera.xyz - i.world)))), 28.0);
            return float4(base * (0.35 + 0.9 * ndl) + spec, 1.0);
        }
        if (kind > 1.5) {
            float3 v = safeN(u.camera.xyz - i.world);
            float sheen = pow(saturate(dot(n, v)), 6.0);
            float3 hair = base * (0.4 + ndl) + sheen * 0.25;
            hair += krackheadHairRim(n, v);
            return float4(hair, 1.0);
        }
        if (kind > 0.5) {
            float3 v = safeN(u.camera.xyz - i.world);
            float grain = frac(sin(dot(i.world.xy, float2(19.7, 47.3))) * 12543.2);
            float crease = smoothstep(0.02, 0.0, abs(fract(i.world.y * 8.0) - 0.5) - 0.42);
            float3 leather = base * (0.75 + 0.25 * grain) * (0.45 + 0.7 * ndl);
            leather += float3(0.15, 0.10, 0.06) * crease;
            leather += krackheadRimLeather(n, v);
            leather += krackheadStitch(i.world.xy);
            return float4(leather, 1.0);
        }
        return float4(base * (0.4 + 0.8 * ndl), 1.0);
    }
    """
}
