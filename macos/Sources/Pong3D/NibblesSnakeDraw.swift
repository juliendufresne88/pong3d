import CPong3D
import simd

/// Pose visuelle du serpent : cases précédentes + interpolation entre deux pas de grille.
struct NibblesPose {
    var sx: [Int16]
    var sy: [Int16]
    var len: Int
    var dir: Int32

    static func capture(_ state: PgNibbles) -> NibblesPose {
        let sx = withUnsafeBytes(of: state.sx) { Array($0.bindMemory(to: Int16.self)) }
        let sy = withUnsafeBytes(of: state.sy) { Array($0.bindMemory(to: Int16.self)) }
        return NibblesPose(sx: sx, sy: sy, len: max(0, min(Int(state.len), Int(PG_NIBBLES_MAX_LEN))), dir: state.dir)
    }

    static let empty = NibblesPose(sx: [], sy: [], len: 0, dir: Int32(PG_NIB_DIR_RIGHT.rawValue))
}

enum NibblesGeom {
    static func yaw(for dir: Int32) -> Float {
        switch dir {
        case Int32(PG_NIB_DIR_RIGHT.rawValue): return Float.pi * 0.5
        case Int32(PG_NIB_DIR_LEFT.rawValue): return -Float.pi * 0.5
        case Int32(PG_NIB_DIR_UP.rawValue): return Float.pi
        default: return 0
        }
    }

    static func forward(for dir: Int32) -> SIMD3<Float> {
        switch dir {
        case Int32(PG_NIB_DIR_RIGHT.rawValue): return SIMD3<Float>(1, 0, 0)
        case Int32(PG_NIB_DIR_LEFT.rawValue): return SIMD3<Float>(-1, 0, 0)
        case Int32(PG_NIB_DIR_UP.rawValue): return SIMD3<Float>(0, 0, -1)
        default: return SIMD3<Float>(0, 0, 1)
        }
    }

    static func lerpYaw(_ a: Float, _ b: Float, _ t: Float) -> Float {
        var d = b - a
        while d > Float.pi { d -= Float.pi * 2 }
        while d < -Float.pi { d += Float.pi * 2 }
        return a + d * t
    }
}

extension MetalRenderer {
    func appendNibblesSnake(opaque: inout [GPUInstance], glow: inout [GPUInstance],
                            state: PgNibbles, from: NibblesPose, alpha: Float,
                            courtWid: Float, courtLen: Float, courtHt: Float,
                            hitFlash: Float, clearFlash: Float) {
        let cw = max(courtWid, 8.0)
        let cl = max(courtLen, 14.0)
        let topY = max(courtHt, 2.8) + 0.05
        let cellW = cw / Float(PG_NIBBLES_W)
        let cellL = cl / Float(PG_NIBBLES_H)
        let cellS = min(cellW, cellL)
        let now = NibblesPose.capture(state)
        let nLen = now.len
        guard nLen > 0 else { return }
        let t = max(0, min(1, alpha))
        let pulse = 0.5 + 0.5 * sin(state.time_sec * 12.0)

        func world(_ gx: Float, _ gy: Float, yOff: Float) -> SIMD3<Float> {
            let wx = (gx + 0.5 - Float(PG_NIBBLES_W) * 0.5) * cellW
            let wz = (gy + 0.5 - Float(PG_NIBBLES_H) * 0.5) * cellL
            return SIMD3<Float>(wx, topY + yOff, wz)
        }

        func interpCell(_ i: Int) -> (Float, Float) {
            let cx = Float(now.sx[i])
            let cy = Float(now.sy[i])
            if i < from.len {
                let px = Float(from.sx[i])
                let py = Float(from.sy[i])
                if abs(cx - px) + abs(cy - py) > 2.5 {
                    return (cx, cy)
                }
                return (px + (cx - px) * t, py + (cy - py) * t)
            }
            return (cx, cy)
        }

        let yawNow = NibblesGeom.yaw(for: now.dir)
        let yawPrev = NibblesGeom.yaw(for: from.dir)
        let headYaw = NibblesGeom.lerpYaw(yawPrev, yawNow, t)
        let fwd = SIMD3<Float>(sin(headYaw), 0, cos(headYaw))
        let side = SIMD3<Float>(fwd.z, 0, -fwd.x)

        for i in (0..<nLen).reversed() {
            let cell = interpCell(i)
            let p = world(cell.0, cell.1, yOff: cellS * 0.48)
            if i == 0 {
                var headCol = SIMD3<Float>(0.10, 0.58, 0.22)
                if hitFlash > 0.05 { headCol = SIMD3<Float>(0.72, 0.12, 0.10) * hitFlash + headCol * (1 - hitFlash) }
                if clearFlash > 0.05 { headCol = SIMD3<Float>(0.85, 0.72, 0.18) * clearFlash + headCol * (1 - clearFlash) }
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.92, cellS * 0.78, cellL * 1.22, ry: headYaw),
                                   headCol, 1.0))
                opaque.append(inst(trs(p.x + fwd.x * cellS * 0.42, p.y + cellS * 0.04, p.z + fwd.z * cellS * 0.42,
                                       cellW * 0.62, cellS * 0.52, cellL * 0.55, ry: headYaw),
                                   headCol * 1.08, 1.0))
                /* Écailles frontales */
                opaque.append(inst(trs(p.x, p.y + cellS * 0.36, p.z, cellW * 0.48, cellS * 0.14, cellL * 0.48, ry: headYaw),
                                   headCol * 1.22, 1.0))
                let eyeY = p.y + cellS * 0.28
                let eyeCol = SIMD3<Float>(1.9, 0.12 + 0.2 * pulse, 0.12)
                let eyeL = p + side * cellS * 0.28 + fwd * cellS * 0.22
                let eyeR = p - side * cellS * 0.28 + fwd * cellS * 0.22
                glow.append(inst(trs(eyeL.x, eyeY, eyeL.z, cellS * 0.22, cellS * 0.20, cellS * 0.22), eyeCol, 1.0))
                glow.append(inst(trs(eyeR.x, eyeY, eyeR.z, cellS * 0.22, cellS * 0.20, cellS * 0.22), eyeCol, 1.0))
                /* Langue fourchue, sortie par à-coups */
                let flick = max(0, sin(state.time_sec * 9.5))
                if flick > 0.35 {
                    let reach = cellS * (0.55 + 0.55 * flick)
                    let tongue = p + fwd * reach
                    glow.append(inst(trs(tongue.x, p.y - cellS * 0.02, tongue.z,
                                         cellS * 0.10, cellS * 0.08, cellS * 0.55, ry: headYaw),
                                     SIMD3<Float>(1.35, 0.12, 0.18), 0.85))
                    let fork = tongue + fwd * cellS * 0.28
                    glow.append(inst(trs(fork.x + side.x * cellS * 0.10, p.y - cellS * 0.02, fork.z + side.z * cellS * 0.10,
                                         cellS * 0.07, cellS * 0.06, cellS * 0.22, ry: headYaw),
                                     SIMD3<Float>(1.45, 0.18, 0.22), 0.80))
                    glow.append(inst(trs(fork.x - side.x * cellS * 0.10, p.y - cellS * 0.02, fork.z - side.z * cellS * 0.10,
                                         cellS * 0.07, cellS * 0.06, cellS * 0.22, ry: headYaw),
                                     SIMD3<Float>(1.45, 0.18, 0.22), 0.80))
                }
            } else {
                let u = Float(i) / Float(max(1, nLen - 1))
                let taper = max(0.28, 1.0 - u * 0.72)
                var bodyCol = SIMD3<Float>(0.08 + 0.12 * pulse, 0.45 * (1 - 0.35 * u), 0.16 + 0.08 * u)
                if hitFlash > 0.05 { bodyCol = SIMD3<Float>(0.62, 0.10, 0.10) * hitFlash + bodyCol * (1 - hitFlash) }
                if clearFlash > 0.05 {
                    bodyCol = SIMD3<Float>(0.70, 0.62, 0.16) * (clearFlash * 0.65) + bodyCol * (1 - clearFlash * 0.65)
                }
                var yaw = headYaw
                if i + 1 < nLen {
                    let a = interpCell(i)
                    let b = interpCell(i - 1)
                    let dx = b.0 - a.0
                    let dy = b.1 - a.1
                    if abs(dx) + abs(dy) > 0.05 {
                        yaw = atan2(dx, dy)
                    }
                } else if i < from.len {
                    yaw = NibblesGeom.yaw(for: from.dir)
                }
                let slither = sin(state.time_sec * 10 + Float(i) * 0.55) * cellS * 0.04 * (1 - u)
                opaque.append(inst(trs(p.x, p.y + slither, p.z,
                                       cellW * 0.78 * taper, cellS * 0.70 * taper, cellL * 0.92 * taper, ry: yaw),
                                   bodyCol, 1.0))
                if i % 2 == 0 && i < 48 {
                    opaque.append(inst(trs(p.x, p.y + cellS * 0.30 * taper, p.z,
                                           cellW * 0.36 * taper, cellS * 0.12 * taper, cellL * 0.40 * taper, ry: yaw),
                                       bodyCol * 1.22, 1.0))
                }
                if i == nLen - 1 {
                    let tip = p - SIMD3<Float>(sin(yaw), 0, cos(yaw)) * cellS * 0.38
                    opaque.append(inst(trs(tip.x, tip.y, tip.z,
                                           cellW * 0.28 * taper, cellS * 0.32 * taper, cellL * 0.55 * taper, ry: yaw),
                                       bodyCol * 0.85, 1.0))
                }
            }
        }
    }

    func appendNibblesBat(opaque: inout [GPUInstance], glow: inout [GPUInstance],
                          state: PgNibbles, courtWid: Float, courtLen: Float, courtHt: Float) {
        let cw = max(courtWid, 8.0)
        let cl = max(courtLen, 14.0)
        let topY = max(courtHt, 2.8) + 0.05
        let cellW = cw / Float(PG_NIBBLES_W)
        let cellL = cl / Float(PG_NIBBLES_H)
        let cellS = min(cellW, cellL)
        let wx = (Float(state.bat_x) + 0.5 - Float(PG_NIBBLES_W) * 0.5) * cellW
        let wz = (Float(state.bat_y) + 0.5 - Float(PG_NIBBLES_H) * 0.5) * cellL
        let batP = SIMD3<Float>(wx, topY + cellS * 0.85, wz)
        let flap = sin(state.bat_wing_phase) * 0.65
        let batCol = SIMD3<Float>(0.14, 0.10, 0.18)
        let wingCol = SIMD3<Float>(0.24, 0.12, 0.30)
        opaque.append(inst(trs(batP.x, batP.y, batP.z, cellS * 0.52, cellS * 0.45, cellS * 0.72), batCol, 1.0))
        opaque.append(inst(trs(batP.x - cellS * 0.16, batP.y + cellS * 0.32, batP.z + cellS * 0.15,
                               cellS * 0.12, cellS * 0.26, cellS * 0.10), batCol, 1.0))
        opaque.append(inst(trs(batP.x + cellS * 0.16, batP.y + cellS * 0.32, batP.z + cellS * 0.15,
                               cellS * 0.12, cellS * 0.26, cellS * 0.10), batCol, 1.0))
        opaque.append(inst(trsMatrix(batP.x - cellS * 0.68, batP.y + sin(state.bat_wing_phase) * cellS * 0.22, batP.z,
                                     0, 0, flap, cellS * 1.05, cellS * 0.08, cellS * 0.58), wingCol, 1.0))
        opaque.append(inst(trsMatrix(batP.x + cellS * 0.68, batP.y + sin(state.bat_wing_phase) * cellS * 0.22, batP.z,
                                     0, 0, -flap, cellS * 1.05, cellS * 0.08, cellS * 0.58), wingCol, 1.0))
        glow.append(inst(trs(batP.x - cellS * 0.12, batP.y + cellS * 0.12, batP.z + cellS * 0.36,
                             cellS * 0.12, cellS * 0.12, cellS * 0.12), SIMD3<Float>(1.8, 0.2, 0.9), 1.0))
        glow.append(inst(trs(batP.x + cellS * 0.12, batP.y + cellS * 0.12, batP.z + cellS * 0.36,
                             cellS * 0.12, cellS * 0.12, cellS * 0.12), SIMD3<Float>(1.8, 0.2, 0.9), 1.0))
    }
}
