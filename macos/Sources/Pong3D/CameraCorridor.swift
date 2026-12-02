import Foundation
import simd

/// Garde de vue pour la caméra « Derrière votre raquette » (PG_CAM_DERRIERE).
///
/// Le décor régional (`RegionScenery`) est planté au fond de la salle (z ≈ -14…-18),
/// pile dans l'axe de la caméra quand le joueur joue « Loin (au fond) » (œil à z = -16).
/// Les maquettes d'arène (`SectionArenes`) respectent déjà des zones sûres, mais
/// d'autres éléments (avatars, guirlandes, phares, pylônes) peuvent encore entrer
/// dans le couloir caméra → raquette → table.
///
/// Cette garde n'altère pas les autres caméras. Dans le mode derrière :
/// les objets dans le couloir derrière la ligne de fond du joueur sont masqués
/// s'ils sont tout près de l'œil (caméra dans un monument) ou rendus semi-
/// transparents s'ils sont un peu plus loin, afin de garder une silhouette
/// d'ambiance sans jamais cacher la raquette, la balle ou l'adversaire.
enum CameraCorridor {
    static let halfW: Float = 6.15
    static let yLo: Float = 0.45
    static let yHi: Float = 10.0
    /// Marge derrière l'œil, pour attraper un monument dans lequel on se trouve.
    static let behindCam: Float = 4.0
    /// Un peu au-delà de la ligne de fond, hors de la table elle-même.
    static let pastBaseline: Float = 0.35
    static let hideDist: Float = 1.6
    static let fadeDist: Float = 9.5
    static let ghost: Float = 0.20

    static func corridor(eye: SIMD3<Float>, courtLen: Float)
        -> (x0: Float, x1: Float, y0: Float, y1: Float, z0: Float, z1: Float) {
        let s: Float = eye.z >= 0 ? 1 : -1
        let zEnd = s * (courtLen * 0.5 + pastBaseline)
        let zBack = eye.z + s * behindCam
        return (-halfW, halfW, yLo, yHi, min(zEnd, zBack), max(zEnd, zBack))
    }

    /// Distance de l'œil à l'AABB (0 si l'œil est à l'intérieur).
    static func aabbDistance(center: SIMD3<Float>, half: SIMD3<Float>, eye: SIMD3<Float>) -> Float {
        let dx = max(0, abs(eye.x - center.x) - half.x)
        let dy = max(0, abs(eye.y - center.y) - half.y)
        let dz = max(0, abs(eye.z - center.z) - half.z)
        return sqrt(dx * dx + dy * dy + dz * dz)
    }

    static func overlaps(_ a0: Float, _ a1: Float, _ b0: Float, _ b1: Float) -> Bool {
        a0 <= b1 && b0 <= a1
    }

    static func inCorridor(center: SIMD3<Float>, half: SIMD3<Float>,
                           eye: SIMD3<Float>, courtLen: Float) -> Bool {
        let c = corridor(eye: eye, courtLen: courtLen)
        return overlaps(center.x - half.x, center.x + half.x, c.x0, c.x1)
            && overlaps(center.y - half.y, center.y + half.y, c.y0, c.y1)
            && overlaps(center.z - half.z, center.z + half.z, c.z0, c.z1)
    }

    /// Multiplicateur d'alpha dans [0, 1]. 1 = inchangé, 0 = retiré.
    static func alphaMul(center: SIMD3<Float>, half: SIMD3<Float>,
                         eye: SIMD3<Float>, courtLen: Float) -> Float {
        guard inCorridor(center: center, half: half, eye: eye, courtLen: courtLen) else { return 1 }
        let d = aabbDistance(center: center, half: half, eye: eye)
        if d <= hideDist { return 0 }
        let t = min(1, max(0, (d - hideDist) / (fadeDist - hideDist)))
        return ghost * t
    }

    /// Centre et demi-étendues AABB d'un cube/sphère unitaire [-0,5, 0,5] transformé.
    static func pose(_ inst: GPUInstance) -> (SIMD3<Float>, SIMD3<Float>) {
        let m = inst.model
        let c = SIMD3<Float>(m.columns.3.x, m.columns.3.y, m.columns.3.z)
        let ax = SIMD3<Float>(m.columns.0.x, m.columns.0.y, m.columns.0.z)
        let ay = SIMD3<Float>(m.columns.1.x, m.columns.1.y, m.columns.1.z)
        let az = SIMD3<Float>(m.columns.2.x, m.columns.2.y, m.columns.2.z)
        let h = SIMD3<Float>(
            0.5 * (abs(ax.x) + abs(ay.x) + abs(az.x)),
            0.5 * (abs(ax.y) + abs(ay.y) + abs(az.y)),
            0.5 * (abs(ax.z) + abs(ay.z) + abs(az.z)))
        return (c, h)
    }

    static func fadeOpaqueToTrans(_ opaque: inout [GPUInstance], _ trans: inout [GPUInstance],
                                  eye: SIMD3<Float>, courtLen: Float) {
        var keep: [GPUInstance] = []
        keep.reserveCapacity(opaque.count)
        for inst in opaque {
            let (c, h) = pose(inst)
            let k = alphaMul(center: c, half: h, eye: eye, courtLen: courtLen)
            if k <= 0.001 { continue }
            if k < 0.999 {
                var faded = inst
                faded.color.w *= k
                trans.append(faded)
            } else {
                keep.append(inst)
            }
        }
        opaque = keep
    }

    static func fadeAlpha(_ arr: inout [GPUInstance], eye: SIMD3<Float>, courtLen: Float) {
        var out: [GPUInstance] = []
        out.reserveCapacity(arr.count)
        for inst in arr {
            let (c, h) = pose(inst)
            let k = alphaMul(center: c, half: h, eye: eye, courtLen: courtLen)
            if k <= 0.001 { continue }
            if k < 0.999 {
                var faded = inst
                faded.color.w *= k
                out.append(faded)
            } else {
                out.append(inst)
            }
        }
        arr = out
    }

    /// Décale l'avatar du joueur (côté caméra) hors du couloir, vers les gradins (x < 0).
    static let characterAlleyX: Float = -7.4
    static func offsetCharacter(_ p: SIMD3<Float>, eyeZ: Float) -> SIMD3<Float> {
        if p.z * eyeZ <= 0 { return p }
        return SIMD3<Float>(characterAlleyX, p.y, p.z)
    }

    static func runSelfTest() -> [String] {
        var fail: [String] = []
        func ok(_ name: String, _ cond: Bool) { if !cond { fail.append(name) } }
        let far = SIMD3<Float>(0, 5.7, -16)
        let near = SIMD3<Float>(0, 5.7, 16)
        let len: Float = 20

        // Mesa / pyramide au fond : caméra loin (dans le monument) → masqué.
        let mesa = (SIMD3<Float>(1, 3.25, -17.5), SIMD3<Float>(4, 3.25, 2))
        ok("mesa-loin-masquee", alphaMul(center: mesa.0, half: mesa.1, eye: far, courtLen: len) == 0)
        // Même mesa vue de près : c'est le décor du fond, on la garde.
        ok("mesa-pres-intacte", alphaMul(center: mesa.0, half: mesa.1, eye: near, courtLen: len) == 1)

        // Gratte-ciel dans l'axe, caméra loin.
        let stack = (SIMD3<Float>(0, 7, -17), SIMD3<Float>(1.5, 7, 1))
        ok("tour-cdmx-masquee", alphaMul(center: stack.0, half: stack.1, eye: far, courtLen: len) == 0)

        // Décor de coin côté joueur (x = 10, z = 11,8, hauteur 2,5) : hors couloir.
        let taxi = (SIMD3<Float>(10.1, 0.5, 11.8), SIMD3<Float>(1.0, 0.5, 0.5))
        ok("taxi-pres-intact", alphaMul(center: taxi.0, half: taxi.1, eye: near, courtLen: len) == 1)

        // Obstacle fictif au centre, juste derrière la raquette du près.
        let block = (SIMD3<Float>(0, 3, 12.5), SIMD3<Float>(1.5, 3, 1))
        let kBlock = alphaMul(center: block.0, half: block.1, eye: near, courtLen: len)
        ok("bloc-central-fondu", kBlock > 0 && kBlock <= ghost)

        // Carreau au sol / médaillon : trop bas, conservé.
        let med = (SIMD3<Float>(0, 0.01, 12.6), SIMD3<Float>(1.5, 0.01, 1.5))
        ok("medaillon-intact", alphaMul(center: med.0, half: med.1, eye: near, courtLen: len) == 1)

        // Plateau de la table : dans le terrain, hors couloir.
        let table = (SIMD3<Float>(0, 0, 0), SIMD3<Float>(6, 0.08, 10))
        ok("table-intacte", alphaMul(center: table.0, half: table.1, eye: near, courtLen: len) == 1)
        ok("table-intacte-loin", alphaMul(center: table.0, half: table.1, eye: far, courtLen: len) == 1)

        // Avatar côté caméra décalé vers les gradins ; l'adversaire reste en place.
        let mine = SIMD3<Float>(0.4, 0.15, 11.6)
        let opp = SIMD3<Float>(-0.2, 0.15, -11.6)
        ok("avatar-decale", offsetCharacter(mine, eyeZ: 16).x == characterAlleyX)
        ok("adversaire-intact", offsetCharacter(opp, eyeZ: 16) == opp)
        ok("avatar-loin-decale", offsetCharacter(opp, eyeZ: -16).x == characterAlleyX)
        return fail
    }
}
