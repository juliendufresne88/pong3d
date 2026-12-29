import CPong3D
import Foundation
import simd

/// Thème visuel d'un palier Nibbles 3D. Les JPEG CC0 du dépôt sont sondés ;
/// s'ils manquent, la palette procédurale reste seule (repli).
struct NibblesTheme {
    var name: String
    var floorTex: String
    var wallTex: String
    var floor: SIMD3<Float>
    var floorAlt: SIMD3<Float>
    var wall: SIMD3<Float>
    var wallCap: SIMD3<Float>
    var glow: SIMD3<Float>
    var accent: SIMD3<Float>
    var prop: SIMD3<Float>
    var floorReady: Bool
    var wallReady: Bool
}

enum NibblesAssets {
    /// Présence d'un albédo CC0, sans exiger Metal : le repli procédural suffit au dessin.
    static func albedoPresent(_ name: String) -> Bool {
        let fm = FileManager.default
        for dir in AppPaths.assetDirs("textures-cc0") {
            if fm.fileExists(atPath: dir + "/" + name + "/albedo.jpg") { return true }
        }
        return false
    }

    static func theme(level: Int) -> NibblesTheme {
        let slot = ((max(level, 1) - 1) % 5) + 1
        var t: NibblesTheme
        switch slot {
        case 1:
            t = NibblesTheme(
                name: "Concert rock",
                floorTex: "bois-planches", wallTex: "metal-rouille",
                floor: SIMD3<Float>(0.16, 0.09, 0.06), floorAlt: SIMD3<Float>(0.28, 0.14, 0.08),
                wall: SIMD3<Float>(0.42, 0.10, 0.10), wallCap: SIMD3<Float>(0.72, 0.22, 0.12),
                glow: SIMD3<Float>(1.35, 0.42, 0.12), accent: SIMD3<Float>(1.15, 0.78, 0.22),
                prop: SIMD3<Float>(0.08, 0.07, 0.07),
                floorReady: false, wallReady: false
            )
        case 2:
            t = NibblesTheme(
                name: "Crypte",
                floorTex: "pierre", wallTex: "brique-rouge",
                floor: SIMD3<Float>(0.14, 0.13, 0.15), floorAlt: SIMD3<Float>(0.22, 0.20, 0.22),
                wall: SIMD3<Float>(0.28, 0.16, 0.14), wallCap: SIMD3<Float>(0.40, 0.24, 0.20),
                glow: SIMD3<Float>(0.55, 0.22, 0.85), accent: SIMD3<Float>(0.95, 0.72, 0.28),
                prop: SIMD3<Float>(0.18, 0.16, 0.14),
                floorReady: false, wallReady: false
            )
        case 3:
            t = NibblesTheme(
                name: "Néons",
                floorTex: "metal-bleu", wallTex: "verre-nuit",
                floor: SIMD3<Float>(0.05, 0.07, 0.12), floorAlt: SIMD3<Float>(0.08, 0.12, 0.20),
                wall: SIMD3<Float>(0.10, 0.18, 0.32), wallCap: SIMD3<Float>(0.18, 0.55, 0.72),
                glow: SIMD3<Float>(0.15, 1.15, 1.25), accent: SIMD3<Float>(1.20, 0.18, 0.85),
                prop: SIMD3<Float>(0.06, 0.08, 0.12),
                floorReady: false, wallReady: false
            )
        case 4:
            t = NibblesTheme(
                name: "Fonderie",
                floorTex: "tole-ondulee", wallTex: "metal-plaque",
                floor: SIMD3<Float>(0.12, 0.12, 0.13), floorAlt: SIMD3<Float>(0.20, 0.18, 0.16),
                wall: SIMD3<Float>(0.32, 0.28, 0.22), wallCap: SIMD3<Float>(0.55, 0.42, 0.22),
                glow: SIMD3<Float>(1.20, 0.55, 0.12), accent: SIMD3<Float>(0.85, 0.85, 0.90),
                prop: SIMD3<Float>(0.16, 0.15, 0.14),
                floorReady: false, wallReady: false
            )
        default:
            t = NibblesTheme(
                name: "Disco",
                floorTex: "carrelage-damier", wallTex: "plastique",
                floor: SIMD3<Float>(0.10, 0.06, 0.14), floorAlt: SIMD3<Float>(0.22, 0.08, 0.24),
                wall: SIMD3<Float>(0.28, 0.10, 0.32), wallCap: SIMD3<Float>(0.55, 0.22, 0.62),
                glow: SIMD3<Float>(1.15, 0.35, 1.05), accent: SIMD3<Float>(0.35, 0.95, 1.10),
                prop: SIMD3<Float>(0.12, 0.08, 0.16),
                floorReady: false, wallReady: false
            )
        }
        t.floorReady = albedoPresent(t.floorTex)
        t.wallReady = albedoPresent(t.wallTex)
        if t.floorReady {
            t.floor *= 0.92
            t.floorAlt *= 1.08
        }
        if t.wallReady {
            t.wallCap *= 1.06
        }
        return t
    }
}

extension MetalRenderer {
    /// Plateau, murs et accessoires du palier courant, posés sur le plexiglas.
    func appendNibblesDecor(opaque: inout [GPUInstance], glow: inout [GPUInstance],
                            state: PgNibbles, theme: NibblesTheme,
                            courtWid: Float, courtLen: Float, courtHt: Float) {
        let cw = max(courtWid, 8.0)
        let cl = max(courtLen, 14.0)
        let topY = max(courtHt, 2.8) + 0.05
        let cellW = cw / Float(PG_NIBBLES_W)
        let cellL = cl / Float(PG_NIBBLES_H)
        let cellS = min(cellW, cellL)
        let pulse = 0.5 + 0.5 * sin(state.time_sec * 3.4)

        func cellPos(_ gx: Int, _ gy: Int, yOff: Float = 0) -> SIMD3<Float> {
            let wx = (Float(gx) + 0.5 - Float(PG_NIBBLES_W) * 0.5) * cellW
            let wz = (Float(gy) + 0.5 - Float(PG_NIBBLES_H) * 0.5) * cellL
            return SIMD3<Float>(wx, topY + yOff, wz)
        }

        opaque.append(inst(trs(0, topY - 0.014, 0, cw * 0.985, 0.020, cl * 0.985), theme.floor, 1.0))

        let grain: Float = theme.floorReady ? 1.0 : 0.0
        for y in 1..<(Int(PG_NIBBLES_H) - 1) {
            for x in 1..<(Int(PG_NIBBLES_W) - 1) {
                if pg_nibbles_wall_at(state.level, Int32(x), Int32(y)) != 0 { continue }
                let odd = ((x + y) & 1) == 1
                if !odd && grain < 0.5 { continue }
                let p = cellPos(x, y, yOff: 0.003)
                var tile = odd ? theme.floorAlt : theme.floor * 1.08
                if theme.floorReady {
                    let n = 0.04 * sin(Float(x) * 1.7 + Float(y) * 0.9)
                    tile += SIMD3<Float>(n, n * 0.6, n * 0.3)
                }
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.92, 0.007, cellL * 0.92), tile, 0.94))
            }
        }

        glow.append(inst(trs(0, topY + 0.008, 0, cw * 0.99, 0.005, cl * 0.99),
                         theme.glow, 0.10 + 0.08 * pulse))

        for y in 0..<Int(PG_NIBBLES_H) {
            for x in 0..<Int(PG_NIBBLES_W) {
                guard pg_nibbles_wall_at(state.level, Int32(x), Int32(y)) != 0 else { continue }
                let p = cellPos(x, y, yOff: cellS * 0.42)
                let wallH = theme.wallReady ? cellS * 0.92 : cellS * 0.85
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.94, wallH, cellL * 0.94), theme.wall, 1.0))
                opaque.append(inst(trs(p.x, p.y + wallH * 0.48, p.z, cellW * 0.78, cellS * 0.08, cellL * 0.78),
                                   theme.wallCap, 1.0))
                if (x + y) % 3 == 0 {
                    glow.append(inst(trs(p.x, p.y + wallH * 0.52, p.z, cellW * 0.48, 0.028, cellL * 0.48),
                                     theme.glow, 0.55 + 0.20 * pulse))
                }
            }
        }

        appendNibblesProps(opaque: &opaque, glow: &glow, theme: theme,
                           cw: cw, cl: cl, topY: topY, cellS: cellS, time: state.time_sec)
    }

    private func appendNibblesProps(opaque: inout [GPUInstance], glow: inout [GPUInstance],
                                    theme: NibblesTheme, cw: Float, cl: Float, topY: Float,
                                    cellS: Float, time: Float) {
        let pulse = 0.5 + 0.5 * sin(time * 5.0)
        switch theme.name {
        case "Concert rock":
            let spots: [(Float, Float)] = [(-cw * 0.42, -cl * 0.40), (cw * 0.42, -cl * 0.40),
                                           (-cw * 0.42, cl * 0.40), (cw * 0.42, cl * 0.40)]
            for (i, s) in spots.enumerated() {
                opaque.append(inst(trs(s.0, topY + cellS * 0.70, s.1, cellS * 1.6, cellS * 1.4, cellS * 1.1),
                                   theme.prop, 1.0))
                opaque.append(inst(trs(s.0, topY + cellS * 1.45, s.1, cellS * 1.2, cellS * 0.18, cellS * 0.9),
                                   theme.wallCap, 1.0))
                glow.append(inst(trs(s.0, topY + cellS * 1.70, s.1, cellS * 0.35, cellS * 0.35, cellS * 0.35),
                                 theme.accent, 0.45 + 0.25 * sin(time * 7 + Float(i))))
            }
        case "Crypte":
            for i in 0..<6 {
                let a = Float(i) / 6 * Float.pi * 2
                let x = cos(a) * cw * 0.40
                let z = sin(a) * cl * 0.40
                opaque.append(inst(trs(x, topY + cellS * 0.55, z, cellS * 0.28, cellS * 1.1, cellS * 0.28),
                                   SIMD3<Float>(0.78, 0.72, 0.58), 1.0))
                glow.append(inst(trs(x, topY + cellS * 1.20, z, cellS * 0.22, cellS * 0.32, cellS * 0.22),
                                 theme.accent, 0.55 + 0.25 * pulse))
            }
        case "Néons":
            for i in 0..<8 {
                let x = (Float(i) - 3.5) * cw * 0.10
                glow.append(inst(trs(x, topY + cellS * 0.08, -cl * 0.46, cw * 0.08, 0.03, 0.06),
                                 i % 2 == 0 ? theme.glow : theme.accent, 0.70))
                glow.append(inst(trs(x, topY + cellS * 0.08, cl * 0.46, cw * 0.08, 0.03, 0.06),
                                 i % 2 == 0 ? theme.accent : theme.glow, 0.70))
            }
        case "Fonderie":
            for i in 0..<4 {
                let x = (Float(i) - 1.5) * cw * 0.22
                opaque.append(inst(trs(x, topY + cellS * 0.85, -cl * 0.44, cellS * 0.9, cellS * 1.7, cellS * 0.7),
                                   theme.prop, 1.0))
                glow.append(inst(trs(x, topY + cellS * 1.80, -cl * 0.44, cellS * 0.4, cellS * 0.25, cellS * 0.4),
                                 theme.glow, 0.40 + 0.30 * pulse))
            }
        default:
            for i in 0..<10 {
                let a = Float(i) / 10 * Float.pi * 2 + time * 0.7
                let x = cos(a) * cw * 0.38
                let z = sin(a) * cl * 0.38
                glow.append(inst(trs(x, topY + cellS * (0.9 + 0.25 * sin(time * 4 + Float(i))), z,
                                     cellS * 0.28, cellS * 0.28, cellS * 0.28),
                                 i % 2 == 0 ? theme.glow : theme.accent, 0.65))
            }
        }
    }
}
