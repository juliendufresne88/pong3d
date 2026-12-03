import Foundation

/// Logique « Hard as Fuck » : une texture2DArray, Ozzy, balle par salle.
/// Ne lie pas Metal : le nuanceur est relu comme texte.
@main
struct CharacterDetailTest {
    static func main() {
        var fail: [String] = []
        func check(_ ok: Bool, _ name: String) {
            if !ok { fail.append(name) }
        }

        check(CharacterDetail.texturePasses == 1, "un seul passage")
        check(CharacterDetail.sliceCount == 30, "30 tranches")
        check(CharacterDetail.traits.count == 30, "30 fiches")
        check(CharacterDetail.ballSliceCount == 27, "27 balles")
        check(CharacterDetail.ballStyles.count == 27, "27 styles")

        let leather = CharacterDetail.Leather.self
        check(leather.metalness == 0, "cuir diélectrique")
        check(leather.roughness > 0.25 && leather.roughness < 0.7, "rugosité cuir")
        check(leather.specularF0 > 0.04 && leather.specularF0 < 0.12, "F0 cuir")
        check(leather.roughnessAt(u: 0.5, v: 0.5) > leather.roughnessAt(u: 0.2, v: 0.8), "pli plus rugueux")

        var sigs = Set<String>()
        for id in 0..<30 {
            var acc: UInt32 = 0
            for y in stride(from: 0, to: CharacterDetail.sliceSize, by: 8) {
                for x in stride(from: 0, to: CharacterDetail.sliceSize, by: 8) {
                    let p = CharacterDetail.pixel(id: id, x: x, y: y)
                    acc = acc &* 16777619 &+ UInt32(p.r) &+ (UInt32(p.g) << 8) &+ (UInt32(p.b) << 16)
                }
            }
            sigs.insert(String(acc))
            let bytes = CharacterDetail.sliceBytes(id: id)
            check(bytes.count == 128 * 128 * 4, "taille tranche \(id)")
            let probe = CharacterDetail.pixel(id: id, x: 40, y: 90)
            let o = (90 * 128 + 40) * 4
            check(bytes[o] == probe.r && bytes[o + 1] == probe.g && bytes[o + 3] == probe.rough, "octets \(id)")
            var skinSum: Float = 0
            var skinN: Float = 0
            var faceMin: Float = 999
            for y in 0..<128 {
                let v = Float(y) / 128
                if v >= CharacterDetail.clothBand && v < CharacterDetail.skinBand {
                    let p = CharacterDetail.pixel(id: id, x: 64, y: y)
                    skinSum += Float(p.r) + Float(p.g) + Float(p.b)
                    skinN += 1
                } else if v >= CharacterDetail.skinBand {
                    for x in [44, 64, 82] {
                        let p = CharacterDetail.pixel(id: id, x: x, y: y)
                        faceMin = min(faceMin, Float(p.r) + Float(p.g) + Float(p.b))
                    }
                }
            }
            check(skinN > 0 && faceMin + 30 < skinSum / skinN, "visage plus sombre \(id)")
        }
        check(sigs.count == 30, "planches distinctes")

        check(CharacterDetail.traits[0].hair == "long" && CharacterDetail.traits[0].outfit.contains("cardigan"), "Wyatt")
        check(CharacterDetail.traits[4].hair == "bald", "Prescott chauve")
        check(CharacterDetail.traits[29].outfit.contains("cardigan") && CharacterDetail.traits[29].expression.contains("yell"), "Marguerite")

        let longHair = CharacterDetail.figure(id: 0, time: 0.2, scale: 1)
        check(longHair.contains { $0.region == CharacterDetail.regCloth && $0.slice == 0 }, "vêtement tranche 0")
        check(longHair.contains { $0.region == CharacterDetail.regFace && $0.slice == 0 }, "visage tranche 0")
        check(longHair.filter { $0.region == CharacterDetail.regHair }.count >= 8 * 5, "cheveux longs")
        let bald = CharacterDetail.figure(id: 4, time: 0, scale: 1)
        check(!bald.contains { $0.region == CharacterDetail.regHair }, "pas de cheveux si chauve")

        let moved = CharacterDetail.place([
            CharacterDetail.Part(x: 1, y: 0, z: 0, sx: 1, sy: 1, sz: 1, yaw: 0,
                                 rgb: SIMD3(1, 0, 0), alpha: 1, glow: 0, region: 1, slice: 0, rough: 0),
        ], at: SIMD3(0, 0, 0), yaw: .pi / 2)
        check(abs(moved[0].x) < 1e-4 && abs(moved[0].z + 1) < 1e-4, "rotation yaw")

        let oz = CharacterDetail.ozzy(time: 0.4, tossing: true, tossU: 0.5)
        let jacket = oz.filter { $0.region == CharacterDetail.regLeather }
        check(jacket.contains { abs($0.rough - CharacterDetail.Leather.roughness) < 1e-4
                && abs($0.rgb.x - CharacterDetail.Leather.albedo.x) < 1e-4
                && abs($0.rgb.y - CharacterDetail.Leather.albedo.y) < 1e-4
                && abs($0.rgb.z - CharacterDetail.Leather.albedo.z) < 1e-4 }, "veste albedo")
        check(jacket.contains { abs($0.rough - CharacterDetail.Leather.creaseRoughness) < 1e-4 }, "pli de veste")
        let hair = oz.filter { $0.region == CharacterDetail.regHair }
        check(hair.count >= 16 * 4, "mèches d'Ozzy")
        let head = oz.first { $0.region == CharacterDetail.regFace }
        check(head != nil && hair.contains { $0.y > (head?.y ?? 0) }, "cheveux sur le bloc")
        check(!oz.contains { $0.region == CharacterDetail.regBall }, "la balle de service n'est pas un cube")

        var surfaces = Set<Int>()
        var ballSigs = Set<UInt32>()
        let places = Set(CharacterDetail.ballStyles.map(\.place))
        for a in 0..<27 {
            let st = CharacterDetail.ballStyle(arena: a)
            surfaces.insert(st.surface)
            check(st.place == CharacterDetail.ballStyles[a].place, "salle \(a)")
            var acc: UInt32 = UInt32(a)
            for y in stride(from: 0, to: 64, by: 8) {
                for x in stride(from: 0, to: 64, by: 8) {
                    let p = CharacterDetail.ballPixel(arena: a, x: x, y: y)
                    acc = acc &* 16777619 &+ UInt32(p.r) &+ (UInt32(p.g) << 8) &+ (UInt32(p.b) << 16) &+ UInt32(p.rough)
                }
            }
            ballSigs.insert(acc)
            let bytes = CharacterDetail.ballBytes(arena: a)
            check(bytes.count == 64 * 64 * 4, "taille balle \(a)")
            let burst = CharacterDetail.burst(for: st, power: 1)
            let bits = (burst.sparkN > 0 ? 1 : 0) + (burst.smokeN > 0 ? 1 : 0) + (burst.fireN > 0 ? 1 : 0) + (burst.energyN > 0 ? 1 : 0)
            check(bits >= 2, "éclat \(a)")
        }
        check(surfaces == Set(0..<27), "surfaces 0…26")
        check(ballSigs.count == 27, "textures de balle distinctes")
        check(places.contains("New York") && places.contains("Mexico") && places.contains("Moscou") && places.contains("Québec"), "quatre pays")

        let frost = CharacterDetail.ballStyles.first { $0.trailKind == 3 }!
        let frostStamps = CharacterDetail.trailStamps(style: frost, index: 2, count: 10, radius: 0.2)
        check(frostStamps.count == 2 && frostStamps.allSatisfy { !$0.gap }, "traînée givre")
        let confetti = CharacterDetail.ballStyles.first { $0.trailKind == 4 }!
        let conf = CharacterDetail.trailStamps(style: confetti, index: 3, count: 10, radius: 0.2)
        check(conf.count == 1 && conf[0].gap, "confettis espacés")
        let ribbon = CharacterDetail.ballStyles.first { $0.trailKind == 0 }!
        check(CharacterDetail.trailStamps(style: ribbon, index: 1, count: 8, radius: 0.2).count == 2, "ruban")

        let gpu = (try? String(contentsOfFile: "macos/Sources/Pong3D/CharacterDetailGPU.swift", encoding: .utf8)) ?? ""
        check(gpu.contains("texture2d_array<float> chars"), "tableau personnages")
        check(gpu.contains("texture2d_array<float> balls"), "tableau balles")
        check(gpu.contains("d.arrayLength = slices"), "longueur = nombre de tranches")
        check(gpu.contains("slices: CharacterDetail.sliceCount"), "30 liées d'un coup")
        check(gpu.contains("CharacterDetail.Leather.specularF0"), "F0 lu depuis le cuir")
        check(gpu.contains("CharacterDetail.Leather.roughness"), "rugosité lue depuis le cuir")
        check(gpu.components(separatedBy: "makeTexture").count == 2, "une seule texture créée")

        if fail.isEmpty {
            fputs("test-character-detail : OK\n", stdout)
            exit(0)
        }
        fputs("test-character-detail : ÉCHEC : \(fail.joined(separator: ", "))\n", stderr)
        exit(1)
    }
}
