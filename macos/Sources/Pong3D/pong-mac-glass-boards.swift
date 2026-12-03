import Metal
import simd

// Krackhead Productions. Pong 3D Mac, M5 Max, Metal 4, 3456×2234 à 120 Hz.
// Vitre + fibre de verre, 32 traces d'usure, bandes rayées au pixel (fwidth).
// Hard as Fuck grave plus fort (wearGain).
//
// GlassBoards.tick(fx.dt)
// if hit { GlassBoards.noteHit(ball) }
// var wear = GlassBoards.uniforms(ball: ball, time: bv.time_sec)
// enc.setFragmentBytes(&wear, length: MemoryLayout<GlassWear>.stride, index: 3)
// let n = GlassBoards.stamp(into: instances, cap: cap, start: 0)
// pipeline fragment = glassPS, blend alpha, instanceCount = n

struct GlassWear {
    var ball: SIMD4<Float>
    var params: SIMD4<Float>
    var h00, h01, h02, h03, h04, h05, h06, h07: SIMD4<Float>
    var h08, h09, h10, h11, h12, h13, h14, h15: SIMD4<Float>
    var h16, h17, h18, h19, h20, h21, h22, h23: SIMD4<Float>
    var h24, h25, h26, h27, h28, h29, h30, h31: SIMD4<Float>
}

enum GlassBoards {
    static let tempo = "Hard as Fuck"
    static let wearGain: Float = 1.8
    /// Largeur monde d'une bande. fwidth la garde à ~1 px en 3456×2234.
    static let bandWidth: Float = 0.028
    static let hitSlots = 32

    private static var marks = [SIMD4<Float>](repeating: .zero, count: hitSlots)
    private static var count = 0

    static func noteHit(_ p: SIMD3<Float>) {
        var weakest = 0
        for i in 1..<hitSlots where marks[i].w < marks[weakest].w { weakest = i }
        let slot = count < hitSlots ? count : weakest
        if count < hitSlots { count += 1 }
        marks[slot] = SIMD4(p.x, p.y, p.z, 1)
    }

    static func tick(_ dt: Float) {
        let d = min(max(dt, 0), 1.0 / 120.0)
        for i in 0..<hitSlots { marks[i].w = max(0, marks[i].w - d * 0.045) }
    }

    static func uniforms(ball: SIMD3<Float>, time t: Float) -> GlassWear {
        let z = SIMD4<Float>.zero
        var h = [SIMD4<Float>](repeating: z, count: 32)
        for i in 0..<hitSlots { h[i] = marks[i] }
        return GlassWear(
            ball: SIMD4(ball, 0.055),
            params: SIMD4(Float(count), t, wearGain, bandWidth),
            h00: h[0], h01: h[1], h02: h[2], h03: h[3], h04: h[4], h05: h[5], h06: h[6], h07: h[7],
            h08: h[8], h09: h[9], h10: h[10], h11: h[11], h12: h[12], h13: h[13], h14: h[14], h15: h[15],
            h16: h[16], h17: h[17], h18: h[18], h19: h[19], h20: h[20], h21: h[21], h22: h[22], h23: h[23],
            h24: h[24], h25: h[25], h26: h[26], h27: h[27], h28: h[28], h29: h[29], h30: h[30], h31: h[31]
        )
    }

    /// Quatre faces : verre clair devant/derrière, fibre de verre sur les retours, lisse aluminium, plinthe.
    static func stamp(into buffer: MTLBuffer, cap: Int, start: Int) -> Int {
        let raw = buffer.contents().bindMemory(to: GPUInstance.self, capacity: cap)
        var n = start
        func pane(_ x: Float, _ y: Float, _ z: Float, _ s: SIMD3<Float>, _ kind: Float, _ rgb: SIMD3<Float>) {
            if n >= cap { return }
            var m = matrix_identity_float4x4
            m.columns.0 = SIMD4(s.x, 0, 0, 0)
            m.columns.1 = SIMD4(0, s.y, 0, 0)
            m.columns.2 = SIMD4(0, 0, s.z, 0)
            m.columns.3 = SIMD4(x, y, z, 1)
            raw[n] = GPUInstance(model: m, color: SIMD4(rgb, 0.38), extra: SIMD4(0.02, kind, 0, 0))
            n += 1
        }
        pane(0, 0.92, -1.62, SIMD3(1.82, 0.62, 0.008), 0, SIMD3(0.78, 0.88, 0.94))
        pane(0, 0.92, -1.605, SIMD3(1.78, 0.58, 0.006), 1, SIMD3(0.80, 0.86, 0.82))
        pane(0, 0.92, 1.62, SIMD3(1.82, 0.62, 0.008), 0, SIMD3(0.78, 0.88, 0.94))
        pane(0, 0.92, 1.605, SIMD3(1.78, 0.58, 0.006), 1, SIMD3(0.80, 0.86, 0.82))
        pane(-1.84, 0.92, 0, SIMD3(0.008, 0.62, 1.55), 1, SIMD3(0.76, 0.84, 0.80))
        pane(1.84, 0.92, 0, SIMD3(0.008, 0.62, 1.55), 1, SIMD3(0.76, 0.84, 0.80))
        pane(0, 0.30, -1.64, SIMD3(1.86, 0.045, 0.02), 2, SIMD3(0.95, 0.78, 0.12))
        pane(0, 1.52, -1.64, SIMD3(1.86, 0.02, 0.018), 2, SIMD3(0.72, 0.74, 0.76))
        pane(0, 0.30, 1.64, SIMD3(1.86, 0.045, 0.02), 2, SIMD3(0.95, 0.78, 0.12))
        pane(0, 1.52, 1.64, SIMD3(1.86, 0.02, 0.018), 2, SIMD3(0.72, 0.74, 0.76))
        return n - start
    }

    static let shader = """
    struct GlassWear {
        float4 ball;
        float4 params;
        float4 hits[32];
    };
    fragment float4 glassPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                            constant GlassWear &g [[buffer(3)]]) {
        float3 n = safeN(i.nrm);
        float3 v = safeN(u.camera.xyz - i.world);
        float ndv = saturate(dot(n, v));
        float fres = pow(1.0 - ndv, 4.0);
        float kind = i.extra.y;
        float2 uv = i.world.xy;
        float bw = max(g.params.w, 1e-4);
        float fy = uv.y / bw;
        float aa = max(fwidth(fy), 1e-3);
        float stripe = smoothstep(0.0, aa, abs(fract(fy) - 0.5) - 0.22);
        float3 ink = mix(float3(0.96, 0.97, 0.98), float3(0.02, 0.02, 0.025), stripe);
        float3 band = mix(ink, float3(0.93, 0.72, 0.08), smoothstep(0.04, 0.0, abs(uv.y - 0.30)));
        float scuff = 0.0;
        int lim = int(min(g.params.x, 32.0));
        for (int k = 0; k < 32; ++k) {
            if (k >= lim) break;
            float d = length(i.world.xyz - g.hits[k].xyz);
            scuff += g.hits[k].w * exp(-d * d * (140.0 / max(g.params.z, 0.2)));
        }
        float live = exp(-pow(length(i.world.xyz - g.ball.xyz) / max(g.ball.w, 0.02), 2.0));
        scuff = saturate(scuff + live * 0.45);
        float3 col = i.color.rgb;
        if (kind < 0.5) col = mix(col, band, 0.72);
        else if (kind < 1.5) {
            float fiber = frac(sin(dot(uv * 18.0, float2(12.9, 78.2))) * 43758.5);
            col = mix(col, float3(0.62, 0.70, 0.66), 0.35 + 0.15 * fiber);
            col = mix(col, band, 0.25);
        } else {
            col = i.color.rgb * (0.55 + 0.45 * saturate(dot(n, safeN(u.light.xyz))));
            return float4(col, 1.0);
        }
        col += float3(0.9, 0.93, 0.95) * fres * (kind > 0.5 ? 0.22 : 0.7);
        col = mix(col, float3(0.68, 0.70, 0.66), scuff * 0.85);
        float alpha = (kind > 0.5 ? 0.48 : 0.20) + fres * 0.28 + scuff * 0.18;
        return float4(col, saturate(alpha));
    }
    """
}
