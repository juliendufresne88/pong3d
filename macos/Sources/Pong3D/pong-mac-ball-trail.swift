import Metal
import simd

// Krackhead Productions. Pong 3D Mac, M5 Max, Metal 4.
// 3456×2234, 120 Hz. Traînée de balle en ruban, un sommet par tick.
// N'écrit pas dans la foule (160×64×2), ne change pas CourtLight.shadowSize (4096),
// ne clear pas BallScuffAtlas.
//
// BallTrail.note(ball, time: bv.time_sec)
// BallTrail.upload(buffer)
// draw triangleStrip, vertexCount = BallTrail.vertexCount, pipeline trailPS.
// Le ruban est dans son propre tampon, pas dans `instances`.

enum BallTrail {
    static let tempo = "Hard as Fuck"
    static let samples = 180
    static let vertexCount = samples * 2
    /// Largeur monde. À 3456 px de large, ~2 px au milieu du ruban, plus fin à la queue.
    static let width: Float = 0.035

    private static var pts = [SIMD4<Float>](repeating: .zero, count: samples)
    private static var count = 0
    private static var cursor = 0

    static func note(_ ball: SIMD3<Float>, time t: Float) {
        pts[cursor] = SIMD4(ball.x, ball.y, ball.z, t)
        cursor = (cursor + 1) % samples
        if count < samples { count += 1 }
    }

    static func upload(_ buffer: MTLBuffer, eye: SIMD3<Float>) {
        let raw = buffer.contents().bindMemory(to: TrailVert.self, capacity: vertexCount)
        let n = count
        if n < 2 {
            for i in 0..<vertexCount {
                raw[i] = TrailVert(pos: .zero, side: 0, age: 1)
            }
            return
        }
        for i in 0..<samples {
            if i >= n {
                raw[i * 2] = TrailVert(pos: .zero, side: 0, age: 1)
                raw[i * 2 + 1] = TrailVert(pos: .zero, side: 0, age: 1)
                continue
            }
            let src = (cursor - n + i + samples * 2) % samples
            let p = pts[src]
            let newer = (i + 1 < n) ? pts[(src + 1) % samples] : p
            var dir = SIMD3(newer.x - p.x, newer.y - p.y, newer.z - p.z)
            if simd_length(dir) < 1e-4 { dir = SIMD3(0, 0.01, 1) }
            dir = simd_normalize(dir)
            let toEye = eye - SIMD3(p.x, p.y, p.z)
            var side = simd_cross(dir, simd_length(toEye) > 1e-4 ? simd_normalize(toEye) : SIMD3(0, 1, 0))
            if simd_length(side) < 1e-3 { side = SIMD3(1, 0, 0) }
            side = simd_normalize(side)
            let age = n <= 1 ? 0 : 1 - Float(i) / Float(n - 1)
            let w = width * age * age
            let c = SIMD3(p.x, p.y, p.z)
            raw[i * 2] = TrailVert(pos: c - side * w, side: -1, age: age)
            raw[i * 2 + 1] = TrailVert(pos: c + side * w, side: 1, age: age)
        }
    }

    static func makeBuffer(_ device: MTLDevice) -> MTLBuffer {
        device.makeBuffer(length: vertexCount * MemoryLayout<TrailVert>.stride, options: .storageModeShared)!
    }

    static let shader = """
    struct TrailVert {
        float3 pos;
        float side;
        float age;
    };
    struct TrailOut {
        float4 pos [[position]];
        float age;
        float side;
    };
    vertex TrailOut trailVS(uint vid [[vertex_id]],
                            const device TrailVert *v [[buffer(0)]],
                            constant Uniforms &u [[buffer(1)]]) {
        TrailOut o;
        o.pos = u.viewProj * float4(v[vid].pos, 1.0);
        o.age = v[vid].age;
        o.side = v[vid].side;
        return o;
    }
    fragment float4 trailPS(TrailOut i [[stage_in]], constant float3 &tint [[buffer(2)]]) {
        float edge = 1.0 - abs(i.side);
        float aa = max(fwidth(i.side), 1e-3);
        float core = smoothstep(0.0, aa * 2.0, edge);
        float fade = i.age * i.age;
        float3 col = krackheadTrailTint(i.age, tint);
        return float4(col * core, saturate(fade * core));
    }
    """
}

struct TrailVert {
    var pos: SIMD3<Float>
    var side: Float
    var age: Float
}
