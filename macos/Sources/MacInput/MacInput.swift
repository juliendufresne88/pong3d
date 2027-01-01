import Foundation

/// Contrôles MacBook Pro (M5 Max, panneau 3456×2234) : stick radial, deux manettes,
/// pointeur Retina, focus et sortie de plein écran.
///
/// Le cœur du jeu reste numérique (`PG_KEY_*`). Ici on prépare un état propre :
/// zone morte radiale calibrée, joueurs séparés, et décisions testables sans AppKit.

public enum GameKey {
    public static let p1Left: UInt32 = 1 << 0
    public static let p1Right: UInt32 = 1 << 1
    public static let p1Up: UInt32 = 1 << 2
    public static let p1Down: UInt32 = 1 << 3
    public static let p2Left: UInt32 = 1 << 4
    public static let p2Right: UInt32 = 1 << 5
    public static let p2Up: UInt32 = 1 << 6
    public static let p2Down: UInt32 = 1 << 7
    public static let any: UInt32 = 1 << 12
    public static let back: UInt32 = 1 << 9
    public static let ok: UInt32 = 1 << 10
}

public enum MacKeyboard {
    /// Navigation fixe hors partie. L'espace valide les menus ; en partie, il sert au Smash.
    public static let fixed: [UInt16: UInt32] = [
        123: GameKey.p1Left, 124: GameKey.p1Right,
        125: GameKey.p1Down, 126: GameKey.p1Up,
        36: GameKey.ok, 76: GameKey.ok, 49: GameKey.ok, 53: GameKey.back,
    ]
}

/// Zone morte radiale. Le DualSense Edge recentre plus serré qu'une DualSense :
/// une zone axiale de 0,2 mange les diagonales légères et traite le bruit en carré.
public struct StickProfile: Equatable, Sendable {
    public var deadzone: Float
    public var outer: Float
    public var name: String

    public static let dualSenseEdge = StickProfile(deadzone: 0.07, outer: 0.97, name: "DualSense Edge")
    public static let dualSense = StickProfile(deadzone: 0.11, outer: 0.98, name: "DualSense")
    public static let generic = StickProfile(deadzone: 0.15, outer: 1, name: "Manette")

    public static func resolve(vendorName: String?, productCategory: String? = nil) -> StickProfile {
        let blob = "\(vendorName ?? "") \(productCategory ?? "")".lowercased()
        if blob.contains("edge") { return .dualSenseEdge }
        if blob.contains("dualsense") || blob.contains("dual sense") { return .dualSense }
        return .generic
    }
}

public struct RadialStick: Equatable, Sendable {
    public var x: Float
    public var y: Float

    public init(x: Float, y: Float) {
        self.x = x
        self.y = y
    }

    public static let zero = RadialStick(x: 0, y: 0)

    public var magnitude: Float {
        guard x.isFinite, y.isFinite else { return 0 }
        return (x * x + y * y).squareRoot()
    }

    /// Disque : en dessous de la zone morte, (0, 0). Au-delà, remise à l'échelle linéaire
    /// jusqu'au plafond (souvent < 1 sur un module Edge) pour qu'un stick à fond vaille 1.
    public func calibrated(_ profile: StickProfile) -> RadialStick {
        guard x.isFinite, y.isFinite else { return .zero }
        let dz = min(max(profile.deadzone, 0), 0.95)
        var outer = profile.outer
        if !outer.isFinite || outer <= dz + 1e-4 { outer = 1 }
        let mag = (x * x + y * y).squareRoot()
        if mag <= dz || mag == 0 { return .zero }
        let clamped = min(mag, outer)
        let t = min(max((clamped - dz) / (outer - dz), 0), 1)
        let s = t / mag
        return RadialStick(x: x * s, y: y * s)
    }
}

public struct PadButtons: OptionSet, Equatable, Sendable {
    public var rawValue: UInt32
    public init(rawValue: UInt32) { self.rawValue = rawValue }

    public static let up = PadButtons(rawValue: 1)
    public static let down = PadButtons(rawValue: 2)
    public static let left = PadButtons(rawValue: 4)
    public static let right = PadButtons(rawValue: 8)
    public static let a = PadButtons(rawValue: 16)
    public static let b = PadButtons(rawValue: 32)
    public static let menu = PadButtons(rawValue: 64)
    public static let shoulderL = PadButtons(rawValue: 128)
    public static let shoulderR = PadButtons(rawValue: 256)

    /// A / B / Menu, mêmes valeurs que `PG_PAD_A/B/MENU` (la croix est déjà traduite en directions).
    public var faceRaw: UInt32 { rawValue & (16 | 32 | 64) }
}

public struct PadDeviceSample: Equatable, Sendable {
    public var vendorName: String
    public var productCategory: String
    public var stick: RadialStick
    public var buttons: PadButtons
    /// 1 ou 2 si l'utilisateur a assigné la manette, sinon nil.
    public var playerIndex: Int?
    /// Ordre de branchement stable (0 = la plus ancienne encore présente).
    public var slotHint: Int
    public var smash: Bool = false

    public init(vendorName: String, productCategory: String, stick: RadialStick, buttons: PadButtons, playerIndex: Int?, slotHint: Int) {
        self.vendorName = vendorName
        self.productCategory = productCategory
        self.stick = stick
        self.buttons = buttons
        self.playerIndex = playerIndex
        self.slotHint = slotHint
    }
}

public struct PadAction: Equatable, Sendable {
    public var directions: UInt32
    public var face: UInt32
    public var neutral: Bool
    public var label: String
    public var p1Calibrated: RadialStick
    public var p2Calibrated: RadialStick
}

public enum MacPad {
    /// Bits : 1 = Smash de la première manette, 2 = Smash de la deuxième, 4 = Smash d'une manette quelconque.
    public static func smashBits(devices: [PadDeviceSample]) -> UInt32 {
        let (p1, p2) = assign(devices)
        var bits: UInt32 = 0
        if p1?.smash == true { bits |= 1 }
        if p2?.smash == true { bits |= 2 }
        if devices.contains(where: { $0.smash }) { bits |= 4 }
        return bits
    }

    /// Touches Smash : 1 = joueur local ou joueur 1, 2 = joueur 2 local.
    public static func smashPlayers(bits: UInt32, localTwo: Bool) -> UInt32 {
        if localTwo { return bits & 3 }
        return bits & 4 != 0 ? 1 : 0
    }

    /// Boutons A/B/Menu. En local à deux pendant le jeu, A de la deuxième manette est séparé.
    public static func separatedFaces(devices: [PadDeviceSample], localTwo: Bool, inPlay: Bool) -> (face: UInt32, p2A: Bool) {
        let (p1, p2) = assign(devices)
        var f2 = p2?.buttons.faceRaw ?? 0
        let separate = localTwo && inPlay && (f2 & PadButtons.a.rawValue) != 0
        if separate { f2 &= ~PadButtons.a.rawValue }
        return ((p1?.buttons.faceRaw ?? 0) | f2, separate)
    }

    /// Un axe secondaire ne s'active que s'il vaut au moins cette part de l'axe dominant
    /// (environ 22°). Un stick presque horizontal ne rajoute pas une verticale.
    public static let axisSlant: Float = 0.40

    /// Le stick le plus engagé, après zone morte : le bruit au repos de l'autre stick
    /// (souvent le droit, laissé au centre) ne vole pas un petit mouvement du gauche.
    public static func pickStick(left: RadialStick, right: RadialStick, profile: StickProfile = .generic) -> RadialStick {
        let lc = left.calibrated(profile).magnitude
        let rc = right.calibrated(profile).magnitude
        if lc == 0 && rc == 0 { return .zero }
        return lc >= rc ? left : right
    }

    /// Les manettes ne sont séparées qu'en partie locale à deux, hors réseau.
    public static func separatesPlayers(players: Int, networked: Bool) -> Bool {
        players == 2 && !networked
    }

    public static func actions(devices: [PadDeviceSample], twoPlayers: Bool, inPlay: Bool, shouldersTurnPages: Bool, networked: Bool = false) -> PadAction {
        let (p1, p2) = assign(devices)
        let d1 = p1.map { directionBits($0, player: 1, shoulders: shouldersTurnPages) } ?? 0
        let d2 = p2.map { directionBits($0, player: 2, shoulders: shouldersTurnPages) } ?? 0
        let dirs: UInt32
        if inPlay && networked {
            /* LAN : toutes les manettes locales commandent le joueur local. */
            var merged: UInt32 = 0
            for d in devices {
                merged |= directionBits(d, player: 1, shoulders: shouldersTurnPages)
            }
            dirs = menuDirections(p1: merged, p2: 0)
        } else if inPlay && twoPlayers {
            dirs = d1 | d2
        } else if inPlay {
            dirs = d1
        } else {
            dirs = menuDirections(p1: d1, p2: d2)
        }
        let face = (p1?.buttons.faceRaw ?? 0) | (p2?.buttons.faceRaw ?? 0)
        let neutral = devices.allSatisfy(deviceNeutral)
        return PadAction(
            directions: dirs,
            face: face,
            neutral: neutral,
            label: label(p1, p2),
            p1Calibrated: calibratedStick(p1),
            p2Calibrated: calibratedStick(p2)
        )
    }

    /// Une seule manette est toujours le joueur 1 (même si le système l'a numérotée 2).
    /// À deux, l'index joueur explicite gagne, sinon l'ordre de branchement.
    public static func assign(_ devices: [PadDeviceSample]) -> (PadDeviceSample?, PadDeviceSample?) {
        let sorted = devices.enumerated().sorted { a, b in
            if a.element.slotHint != b.element.slotHint { return a.element.slotHint < b.element.slotHint }
            return a.offset < b.offset
        }.map(\.element)
        if sorted.isEmpty { return (nil, nil) }
        if sorted.count == 1 { return (sorted[0], nil) }
        var p1: PadDeviceSample?
        var p2: PadDeviceSample?
        var used = Set<Int>()
        for (i, d) in sorted.enumerated() {
            if d.playerIndex == 1, p1 == nil { p1 = d; used.insert(i) }
            else if d.playerIndex == 2, p2 == nil { p2 = d; used.insert(i) }
        }
        for (i, d) in sorted.enumerated() where !used.contains(i) {
            if p1 == nil { p1 = d; used.insert(i) }
            else if p2 == nil { p2 = d; used.insert(i) }
        }
        return (p1, p2)
    }

    public static func deviceNeutral(_ d: PadDeviceSample) -> Bool {
        let profile = StickProfile.resolve(vendorName: d.vendorName, productCategory: d.productCategory)
        if d.stick.magnitude > profile.deadzone { return false }
        return d.buttons.isEmpty
    }

    private static func calibratedStick(_ d: PadDeviceSample?) -> RadialStick {
        guard let d else { return .zero }
        return d.stick.calibrated(StickProfile.resolve(vendorName: d.vendorName, productCategory: d.productCategory))
    }

    private static func directionBits(_ d: PadDeviceSample, player: Int, shoulders: Bool) -> UInt32 {
        let v = calibratedStick(d)
        let L: UInt32
        let R: UInt32
        let U: UInt32
        let D: UInt32
        if player == 2 {
            (L, R, U, D) = (GameKey.p2Left, GameKey.p2Right, GameKey.p2Up, GameKey.p2Down)
        } else {
            (L, R, U, D) = (GameKey.p1Left, GameKey.p1Right, GameKey.p1Up, GameKey.p1Down)
        }
        var m = axisBits(v, L, R, U, D)
        if d.buttons.contains(.left) { m |= L }
        if d.buttons.contains(.right) { m |= R }
        if d.buttons.contains(.up) { m |= U }
        if d.buttons.contains(.down) { m |= D }
        if shoulders {
            if d.buttons.contains(.shoulderL) { m |= L }
            if d.buttons.contains(.shoulderR) { m |= R }
        }
        if m & L != 0 && m & R != 0 { m &= ~(L | R) }
        if m & U != 0 && m & D != 0 { m &= ~(U | D) }
        return m
    }

    private static func axisBits(_ v: RadialStick, _ L: UInt32, _ R: UInt32, _ U: UInt32, _ D: UInt32) -> UInt32 {
        let ax = abs(v.x), ay = abs(v.y)
        let m = max(ax, ay)
        if m < 1e-3 { return 0 }
        let slant = m * axisSlant
        var out: UInt32 = 0
        if ax >= slant {
            if v.x < 0 { out |= L } else if v.x > 0 { out |= R }
        }
        if ay >= slant {
            if v.y > 0 { out |= U } else if v.y < 0 { out |= D }
        }
        return out
    }

    /// Menus : les deux sticks pilotent le même curseur. S'ils se contredisent, on n'envoie rien.
    private static func menuDirections(p1: UInt32, p2: UInt32) -> UInt32 {
        let merged = (p1 & 0x0F) | ((p2 >> 4) & 0x0F)
        var o: UInt32 = 0
        let L = GameKey.p1Left, R = GameKey.p1Right, U = GameKey.p1Up, D = GameKey.p1Down
        if merged & L != 0 && merged & R == 0 { o |= L }
        else if merged & R != 0 && merged & L == 0 { o |= R }
        if merged & U != 0 && merged & D == 0 { o |= U }
        else if merged & D != 0 && merged & U == 0 { o |= D }
        return o
    }

    private static func displayName(_ d: PadDeviceSample) -> String {
        let profile = StickProfile.resolve(vendorName: d.vendorName, productCategory: d.productCategory)
        if profile.name == StickProfile.generic.name {
            let v = d.vendorName.trimmingCharacters(in: .whitespacesAndNewlines)
            return v.isEmpty ? profile.name : v
        }
        return profile.name
    }

    private static func label(_ a: PadDeviceSample?, _ b: PadDeviceSample?) -> String {
        switch (a, b) {
        case (nil, nil): return ""
        case let (x?, nil): return displayName(x)
        case let (x?, y?): return "\(displayName(x)) · \(displayName(y))"
        default: return ""
        }
    }
}

/// padGuard : tant que la manette n'est pas revenue au neutre, ses fronts sont ignorés.
/// Sert au dialogue Quitter (un stick encore poussé ne doit pas basculer Oui/Non).
public struct NeutralGuard: Equatable, Sendable {
    public var armed = false
    public init() {}

    public mutating func arm() { armed = true }
    public mutating func disarm() { armed = false }

    /// Vrai = ignorer la manette cette image. L'image du retour au neutre est aussi ignorée,
    /// pour qu'un bouton relâché ne valide pas « Oui ».
    public mutating func blocks(neutral: Bool) -> Bool {
        guard armed else { return false }
        if neutral { armed = false }
        return true
    }
}

public struct FocusGate: Equatable, Sendable {
    public var appActive: Bool
    public var windowKey: Bool

    public init(appActive: Bool = true, windowKey: Bool = false) {
        self.appActive = appActive
        self.windowKey = windowKey
    }

    public var acceptsKeys: Bool { appActive && windowKey }
}

public enum CursorPolicy {
    /// C1 : pas de capture si l'app ou la fenêtre n'a pas le focus, ni pendant l'animation plein écran.
    public static func capture(appActive: Bool, windowKey: Bool, playing: Bool, fullscreenBusy: Bool) -> Bool {
        appActive && windowKey && playing && !fullscreenBusy
    }
}

public enum StuckKeys {
    /// Modificateurs : `keyUp` n'arrive pas (c'est `flagsChanged`), et Verr. Maj. reste « down ».
    public static let modifiers: Set<UInt16> = [54, 55, 56, 57, 58, 59, 60, 61, 62, 63]

    /// C2 : Cmd-Tab / perte de focus. Les keyUp ne seront pas livrés : on lâche tout de suite.
    public static func onResign() -> Set<UInt16> { [] }

    /// C3 : à la reprise, seules les touches encore physiquement enfoncées, sans modificateurs.
    /// Une touche relâchée pendant l'absence n'est pas dans `physicalDown`.
    public static func onResume(physicalDown: Set<UInt16>) -> Set<UInt16> {
        physicalDown.subtracting(modifiers)
    }
}

public struct FullscreenExit: Equatable, Sendable {
    public var optionOn: Bool
    public var busy: Bool
    public var userExit: Bool
    /// Toujours faux : `windowDidExitFullScreen` ne programme pas de ré-entrée.
    public var reenter: Bool

    public static func windowDidExitFullScreen(optionOn: Bool, busy: Bool, userExit: Bool) -> FullscreenExit {
        _ = (optionOn, busy, userExit)
        return FullscreenExit(optionOn: false, busy: false, userExit: false, reenter: false)
    }
}

public enum RetinaPointer {
    public struct Pixel: Equatable {
        public var x: Float
        public var y: Float
        public init(x: Float, y: Float) {
            self.x = x
            self.y = y
        }
    }

    /// Pixel du drawable, origine en haut à gauche (même espace que les boutons).
    /// On multiplie le point *local à la vue* par `drawable / bounds` (égal à
    /// `backingScaleFactor` sur le 3456×2234, soit 2). On n'ajoute pas l'origine
    /// du backing store : `convertToBacking` la décale quand la fenêtre n'est
    /// pas alignée sur une frontière de pixel.
    public static func drawablePixel(
        viewX: Double, viewY: Double,
        boundsX: Double, boundsY: Double, boundsW: Double, boundsH: Double,
        drawableW: Double, drawableH: Double,
        backingScaleFactor: Double
    ) -> Pixel {
        let scale = (backingScaleFactor.isFinite && backingScaleFactor > 0) ? backingScaleFactor : 1
        let sx: Double
        let sy: Double
        if boundsW > 0, drawableW > 0, boundsW.isFinite, drawableW.isFinite {
            sx = drawableW / boundsW
        } else {
            sx = scale
        }
        if boundsH > 0, drawableH > 0, boundsH.isFinite, drawableH.isFinite {
            sy = drawableH / boundsH
        } else {
            sy = scale
        }
        let x = (viewX - boundsX) * sx
        let y = ((boundsY + boundsH) - viewY) * sy
        return Pixel(x: Float(x), y: Float(y))
    }
}
